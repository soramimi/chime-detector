"""Replay recordings and negative controls through the firmware detector."""
from pathlib import Path
import subprocess

import numpy as np
from scipy.io import wavfile
from scipy.signal import iirpeak, lfilter, resample_poly

root = Path(__file__).resolve().parents[1]


def replay(name, signal, expected, starts=()):
    adc = np.clip(np.rint(2048 + signal * 2048), 0, 4095).astype(np.int16)
    output = subprocess.check_output([root / "build/replay"], input=adc.tobytes())
    frames = np.fromstring(output.decode(), sep=" ").reshape(-1, 5)
    events = frames[frames[:, 1] != 0, :3].astype(int).tolist()
    if name == "chime2":
        for ms, _, _ in events:
            # On the unmodified recording the event marks the 30th low frame. Compare two 200 ms windows.
            onset = ms // 10 - 30
            power = frames[onset:onset + 100, 4]
            decay = 10 * np.log10(power[80:].mean() / power[:20].mean())
            print(f"Low tone change at {ms} ms: {decay:.2f} dB")
    print(name, events)
    assert [kind for ms, kind, event in events] == expected, name
    assert [event for ms, kind, event in events if event] == expected[:1], name
    for (ms, kind, event), start in zip(events, starts):
        assert 800 <= ms - start <= 1050, (name, ms, start)


rng = np.random.default_rng(42)
for kind, starts in [(1, [0, 3230, 6490, 9710]), (2, [0, 7700])]:
    rate, x = wavfile.read(root / f"chimes/chime{kind}.wav")
    assert rate == 44100 and x.dtype == np.int16 and x.ndim == 1
    signal = resample_poly(x / 32768., 80, 441)
    expected = [kind] * len(starts)
    replay(f"chime{kind}", signal, expected, starts)
    replay("quiet", signal * .1, expected, starts)
    replay("noise", signal + rng.normal(0, .02, len(signal)), expected, starts)
    if kind == 2:
        # Model microphone response around the low note and one reflected path.
        low = lfilter(*iirpeak(661, 12, fs=8000), signal)
        for gain in [.95, .8, .7, .6, .5]:
            replay(f"low gain {gain}", signal + (gain - 1) * low, expected)
        for delay in range(25, 96, 10):
            echo = np.pad(signal, (delay * 8, 0))[:len(signal)]
            replay(f"echo {delay} ms", .6 * signal + .3 * echo, expected)
    for ratio in [99, 101]:
        replay("pitch and speed", resample_poly(signal, 100, ratio), expected)
    for factor in [.9, 1.1]:
        # Stretch the envelope below using synthetic tones to preserve pitch.
        duration = int(1200 * factor)
        notes = [850, 661] * 3 if kind == 1 else [850] * 4 + [661] * 8
        freq = np.repeat(notes, duration)
        replay("tempo", .5 * np.sin(2*np.pi*np.cumsum(freq)/8000), [kind])

t = np.arange(40000) / 8000
h = .4 * np.sin(2*np.pi*850*t)
l = .4 * np.sin(2*np.pi*661*t)
for name, signal in [("silence", t*0), ("high", h), ("low", l), ("mixed", h+l),
                     ("white noise", rng.normal(0, .1, len(t))),
                     ("wrong period", np.where(t % .6 < .3, h, l))]:
    replay(name, signal, [])

# A high note followed by an unchanging equal mixture is insufficient.
replay("high then mixed", np.where(t < .6, h, h + l), [])
replay("high then silence", np.where(t < .6, h, 0), [])
replay("high then brief low", np.where(t < .6, h, np.where(t < .78, l, 0)), [])
replay("late low dominance", np.where(t < .6, h, np.where(t < 2.1, h+l, l)), [])
