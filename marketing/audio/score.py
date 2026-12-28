import os
# Original 32 s score for the nfpga ad: soft pad + pulse-wave arpeggio + light kick.
import numpy as np, wave
SR = 48000; DUR = 32.0; BPM = 112; beat = 60 / BPM
t = np.arange(int(SR * DUR)) / SR
out = np.zeros_like(t)
def env(n, a=0.005, r=0.25):
    x = np.arange(n) / SR
    return np.minimum(1, x / a) * np.exp(-x / r)
def note(f): return 440 * 2 ** ((f - 69) / 12)
# chord progression, 2 bars each (4 beats/bar): Dm9 - Bbmaj7 - F/A - C(add9)
prog = [[50, 57, 60, 64, 65], [46, 53, 57, 60, 62], [45, 53, 57, 60, 64], [48, 55, 60, 62, 67]]
bar = 4 * beat
# pad
for i in range(int(DUR / (2 * bar)) + 1):
    ch = prog[i % 4]; s = int(i * 2 * bar * SR); n = int(2 * bar * SR)
    if s >= len(t): break
    n = min(n, len(t) - s); x = np.arange(n) / SR
    a = np.minimum(1, x / 0.8) * np.minimum(1, (n / SR - x) / 0.6)
    for m in ch:
        f = note(m)
        out[s:s + n] += 0.035 * a * (np.sin(2 * np.pi * f * x) + 0.35 * np.sin(2 * np.pi * f * 2.003 * x))
# pulse arpeggio (12.5% duty), 16th notes, enters at 5 s
step = beat / 4
for k in range(int(DUR / step)):
    st = k * step
    if st < 5.0 or st > 27.4: continue
    ch = prog[int(st / (2 * bar)) % 4]
    pattern = [0, 2, 3, 4, 3, 2, 1, 2]
    m = ch[pattern[k % 8]] + 12
    s = int(st * SR); n = int(0.16 * SR); n = min(n, len(t) - s); x = np.arange(n) / SR
    ph = (note(m) * x) % 1.0
    out[s:s + n] += 0.05 * np.where(ph < 0.125, 1.0, -0.14) * env(n, 0.002, 0.07)
# kick on beats 1 and 3 from 11 s to 27.4 s
for k in range(int(DUR / beat)):
    st = k * beat
    if st < 11.0 or st > 27.4 or k % 2: continue
    s = int(st * SR); n = int(0.3 * SR); n = min(n, len(t) - s); x = np.arange(n) / SR
    f = 110 * np.exp(-x * 30) + 45
    out[s:s + n] += 0.32 * np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-x * 9)
# end hit at 28.0 s: low D + octave, long tail
s = int(28.0 * SR); n = len(t) - s; x = np.arange(n) / SR
for m, g in ((38, 0.22), (50, 0.12), (57, 0.07), (62, 0.05)):
    out[s:s + n] += g * np.sin(2 * np.pi * note(m) * x) * np.exp(-x / 1.6)
# master: gentle fade in/out, soft clip, normalise
fade = np.minimum(1, t / 1.5) * np.minimum(1, (DUR - t) / 1.2)
out = np.tanh(out * fade * 1.4)
out = out / np.max(np.abs(out)) * 0.7
st = np.stack([out, np.roll(out, int(0.011 * SR)) * 0.96], axis=1)   # slight stereo width
pcm = (st * 32767).astype(np.int16)
with wave.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'score.wav'), 'wb') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())
print('ok', pcm.shape)
