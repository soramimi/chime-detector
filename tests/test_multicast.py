"""Check the Pico W build, provisioning layout and local multicast receiver."""
from pathlib import Path
import socket
import subprocess
import sys
import threading
import unittest

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from configure import configure, MARKER


class MulticastTest(unittest.TestCase):
    firmware = (root / "build/pico_w/blink.uf2").read_bytes()

    def test_settings(self):
        args = ("lab", "test-only", "239.255.42.99", 5000)
        configured = configure(self.firmware, *args)
        pos = self.firmware.index(MARKER) + 16
        expected = b"lab".ljust(33, b"\0") + b"test-only".ljust(64, b"\0")
        expected += bytes([239, 255, 42, 99, 0x13, 0x88])
        self.assertEqual(configured, self.firmware[:pos] + expected + self.firmware[pos+103:])
        for invalid in [configured, self.firmware[:-1], b""]:
            with self.assertRaises(ValueError):
                configure(invalid, *args)
        for invalid in [("", *args[1:]), ("lab", "short", *args[2:]),
                        (*args[:2], "192.168.0.1", 5000), (*args[:3], 65536)]:
            with self.assertRaises(ValueError):
                configure(self.firmware, *invalid)

    def test_listener(self):
        # Send only on loopback, with no forwarding beyond this host.
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
            sender.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton("127.0.0.1"))
            sender.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 0)
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
                probe.bind(("", 0))
                port = probe.getsockname()[1]
            proc = subprocess.Popen([sys.executable, root / "tools/listen.py",
                                     "--port", str(port), "--interface", "127.0.0.1"],
                                    stdout=subprocess.PIPE, text=True)
            timer = threading.Timer(5, proc.kill)
            timer.start()
            try:
                self.assertIn("Listening", proc.stdout.readline())
                template = b'{"event":"chime%u","timestamp":%llu}'
                self.assertIn(template, self.firmware)
                self.assertIn(b'{"event":"heartbeat","timestamp":%llu}', self.firmware)
                sender.sendto(b'{"event":"heartbeat","timestamp":100}', ("239.255.42.99", port))
                for name, message in [
                    ("chime1", b'{"event":"chime1"}'),
                    ("chime2", b'{"event":"chime2","timestamp":5000000000}'),
                ]:
                    sender.sendto(message, ("239.255.42.99", port))
                    self.assertEqual(proc.stdout.readline().strip(), "127.0.0.1 " + name)
            finally:
                timer.cancel()
                proc.terminate()
                proc.wait()
                proc.stdout.close()


if __name__ == "__main__":
    unittest.main()
