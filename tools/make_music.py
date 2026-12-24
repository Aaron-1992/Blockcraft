#!/usr/bin/env python3
"""Composes four more quiet pieces for the game: warm day pads, a spare day melody,
a night piece and a deep drone. All synthesized from sines with slow envelopes,
so they sit behind the recorded sounds instead of competing with them."""
import numpy as np
import soundfile as sf

SR = 44100

def chord(freqs, dur, attack=3.0, release=4.0, bright=0.25, seed=0):
    n = int(dur * SR)
    t = np.arange(n) / SR
    rng = np.random.default_rng(seed)
    out = np.zeros((n, 2))
    env = np.ones(n)
    a, r = int(attack * SR), int(release * SR)
    env[:a] = np.linspace(0, 1, a) ** 1.5
    env[-r:] = np.linspace(1, 0, r) ** 1.5
    for f in freqs:
        drift = 1.0 + 0.0015 * np.sin(2 * np.pi * 0.07 * t + rng.uniform(0, 6))
        ph = 2 * np.pi * f * drift * t
        tone = np.sin(ph) + bright * np.sin(2 * ph) + 0.4 * bright * np.sin(3 * ph)
        pan = rng.uniform(-0.6, 0.6)
        out[:, 0] += tone * (1 - pan) * 0.5
        out[:, 1] += tone * (1 + pan) * 0.5
    return out * env[:, None] * (0.5 / max(len(freqs), 1) ** 0.5)

def pluck(freq, dur=2.5, seed=0, amp=0.3):
    n = int(dur * SR)
    t = np.arange(n) / SR
    rng = np.random.default_rng(seed)
    env = np.exp(-t * 1.8) * (1 - np.exp(-t * 60))
    tone = np.sin(2 * np.pi * freq * t) + 0.5 * np.sin(4 * np.pi * freq * t) + 0.18 * np.sin(6 * np.pi * freq * t)
    pan = rng.uniform(-0.7, 0.7)
    out = np.zeros((n, 2))
    out[:, 0] = tone * env * (1 - pan) * amp
    out[:, 1] = tone * env * (1 + pan) * amp
    return out

def place(dst, src, at_sec):
    i = int(at_sec * SR)
    j = min(len(dst), i + len(src))
    if j > i: dst[i:j] += src[:j - i]

def save(name, audio, peak=0.55):
    audio = audio / max(np.abs(audio).max(), 1e-9) * peak
    # loop seam: fade the last seconds a little and crossfade the head over the tail
    fade = int(4 * SR)
    w = np.linspace(0, 1, fade)[:, None]
    audio[:fade] = audio[:fade] * w + audio[-fade:] * (1 - w)
    audio = audio[:-fade]
    with sf.SoundFile(f'assets/music/{name}.ogg', 'w', samplerate=SR, channels=2, format='OGG', subtype='VORBIS') as f:   # chunked: one huge write crashes the bundled encoder here
        for i in range(0, len(audio), 2 * SR):
            f.write(audio[i:i + 2 * SR].astype(np.float32))
    print(name, round(len(audio) / SR), 's')

def note(semi_from_a4):  # midi to Hz
    return 440.0 * 2 ** ((semi_from_a4 - 69) / 12)

# day_5: warm major pads, I-V-vi-IV in D
roots = [50, 57, 59, 55]           # D A B G (midi-ish roots below chords)
chords = [[38, 50, 54, 57, 62], [33, 45, 49, 52, 57], [35, 47, 51, 54, 59], [31, 43, 47, 50, 55]]
audio = np.zeros((int(96 * SR), 2))
for i, ch in enumerate(chords * 2):
    place(audio, chord([note(m) for m in ch], 13, seed=i), i * 12)
save('day_5', audio)

# day_6: the same sky, but mostly silence and a slow plucked melody
audio = np.zeros((int(110 * SR), 2))
for i, ch in enumerate([chords[0], chords[3], chords[1], chords[2]] * 2):
    place(audio, chord([note(m) for m in ch], 14, bright=0.12, seed=20 + i) * 0.35, i * 14)
melody = [74, 78, 81, 78, 76, 74, 71, 74, 69, 74, 78, 81, 83, 81, 78, 76]
rng = np.random.default_rng(5)
for k, m in enumerate(melody):
    place(audio, pluck(note(m), seed=k), 6 + k * 6.5 + rng.uniform(-1, 1))
save('day_6', audio, peak=0.5)

# night_3: minor pads, sparse high notes, slower
chords = [[38, 50, 53, 57, 60], [36, 48, 52, 55, 59], [34, 46, 50, 53, 58], [36, 48, 52, 55, 60]]
audio = np.zeros((int(120 * SR), 2))
for i, ch in enumerate(chords * 2):
    place(audio, chord([note(m) for m in ch], 16, attack=5, bright=0.15, seed=40 + i) * 0.8, i * 15)
for k, m in enumerate([65, 69, 72, 69, 67, 65, 64, 65, 69, 72, 74, 72]):
    place(audio, pluck(note(m), dur=4, seed=60 + k, amp=0.16), 10 + k * 9.5)
save('night_3', audio, peak=0.45)

# deep_3: a low drone with slow swells and far-off pings
audio = np.zeros((int(100 * SR), 2))
rng = np.random.default_rng(9)
t = np.arange(len(audio)) / SR
swell = 0.6 + 0.4 * np.sin(2 * np.pi * t / 37.0)
for f, amp in [(36.7, 0.5), (55.0, 0.35), (73.4, 0.18), (110.0, 0.08)]:
    tone = np.sin(2 * np.pi * f * t + 0.4 * np.sin(2 * np.pi * 0.05 * t)) * amp * swell
    audio[:, 0] += tone * 0.6
    audio[:, 1] += tone * 0.4 + np.sin(2 * np.pi * f * 1.003 * t) * amp * swell * 0.4
for k in range(7):
    place(audio, pluck(note([50, 53, 57, 60][k % 4]), dur=5, seed=80 + k, amp=0.10), 8 + k * 13 + rng.uniform(0, 4))
save('deep_3', audio, peak=0.5)
