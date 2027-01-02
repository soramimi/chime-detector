"""Listen for chime notifications on the local IPv4 network."""
import argparse
import json
import socket


def listen(group, port, interface):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP) as sock:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.bind(("", port))
        membership = socket.inet_aton(group) + socket.inet_aton(interface)
        sock.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, membership)
        print(f"Listening on {group}:{port}", flush=True)
        while True:
            data, peer = sock.recvfrom(1024)
            try:
                message = json.loads(data.decode("utf-8"))
            except (ValueError, RecursionError):
                continue
            if isinstance(message, dict) and "timestamp" in message:
                timestamp = message.pop("timestamp")
                if type(timestamp) is not int or not 0 <= timestamp < 2**64:
                    continue
            if message in ({"event": "chime1"}, {"event": "chime2"}):
                print(peer[0], message["event"], flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--group", default="239.255.42.99")
    parser.add_argument("--port", type=int, default=5000)
    parser.add_argument("--interface", default="0.0.0.0", help="Local adapter IPv4 address")
    args = parser.parse_args()
    try:
        listen(args.group, args.port, args.interface)
    except KeyboardInterrupt:
        pass
