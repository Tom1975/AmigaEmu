"""Makes Sources/DriveSamples.inc from recordings of real drives, all in the public domain (CC0 1.0) :

- Head, disk inserted, ejected : "Amiga 600 floppy drive sounds" by asie
  https://opengameart.org/content/amiga-600-floppy-drive-sounds
- Motor : "Floppy disk (3.5"), reading" by Joseph Sardin, BigSoundBank.com
  https://bigsoundbank.com/s1396.html

make_drive_samples.py <folder of the .ogg files of asie> <1396.wav> <output .inc>
Needs numpy and soundfile.
"""
import sys
import numpy as np
import soundfile as sf

RATE = 44100
source, motor_file, output = sys.argv[1:4]


def load(path):
    x, rate = sf.read(path)
    assert x.ndim == 1
    if rate != RATE:            # Band-limited (FFT)
        n = int(len(x) * RATE / rate)
        spectrum = np.fft.rfft(x)[: n // 2 + 1]
        x = np.fft.irfft(np.pad(spectrum, (0, n // 2 + 1 - len(spectrum))), n) * RATE / rate
    return x


def high_pass(x, frequency):
    spectrum = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    return np.fft.irfft(spectrum * (f ** 4 / (f ** 4 + frequency ** 4)), len(x))


def fade(x, start, end):
    x = x.copy()
    x[:start] *= np.linspace(0, 1, start)
    x[-end:] *= np.linspace(1, 0, end) ** 2
    return x


def loop(x, start, end, cross):
    """x[start:end] can be repeated : its end becomes what comes before its start"""
    x = x.copy()
    k = np.linspace(0, 1, cross)
    a, b = x[end - cross:end], x[start - cross:start]
    r = np.dot(a, b) / np.sqrt(np.dot(a, a) * np.dot(b, b))
    x[end - cross:end] = (a * (1 - k) + b * k) / np.sqrt(1 - 2 * k * (1 - k) * (1 - r))     # Constant power
    return x


def level(x):
    return np.sqrt(np.mean(x * x))


arrays, seeks = [], []

# Seeks : (file, start of the burst, end) in seconds, about
for name, start, end in (("floppy_access6", 0.50, 0.80), ("floppy_access3", 0.82, 1.08), ("floppy_access1", 0.07, 0.25)):
    x = high_pass(load(f"{source}/{name}.ogg"), 80)
    env = np.sqrt(np.convolve(x * x, np.ones(44) / 44, "same"))
    a, b = int(start * RATE), int(end * RATE)
    limit = 0.25 * np.median(env[a + 2000:b - 2000])
    on = a + int(np.argmax(env[a:b] > limit))
    off = b - int(np.argmax(env[a:b][::-1] > limit))
    # Period of the steps
    body = x[on + 1000:off - 1500]
    corr = np.array([np.dot(body[:-lag], body[lag:]) for lag in range(90, 200)])
    period = 90 + int(np.argmax(corr))
    on -= 40
    loop_start = 8 * period
    loop_end = loop_start + (off - on - 700 - loop_start) // period * period
    last = min(off + int(0.13 * RATE), len(x))
    # Where the last step rings alone
    tail = off - on - 60
    seek = x[on:last] / level(x[on + loop_start:on + loop_end]) * 0.075
    seek = loop(fade(seek, 20, 2500), loop_start, loop_end, period * 2)
    arrays.append((f"SEEK_{len(seeks)}", seek))
    seeks.append((loop_start, loop_end, tail, period))
    print(f"{name}: {(off - on) / RATE * 1000:.0f} ms, step every {period / RATE * 1000:.2f} ms,"
          f" correlation {corr.max() / np.dot(body, body):.2f}, peak {abs(seek).max():.2f}")

for name, start, end in (("insert", 0.04, 0.40), ("eject", 0.015, 0.48)):
    x = high_pass(load(f"{source}/floppy_{name}.ogg"), 60)[int(start * RATE):int(end * RATE)]
    arrays.append((name.upper(), fade(x / abs(x).max() * 0.6, 100, 4000)))

# Motor : 10 turns (2 s)
cross = RATE // 5
x = high_pass(load(motor_file), 50)[int(12 * RATE) - cross:int(14 * RATE)]
x = loop(x, cross, len(x), cross)[cross:]
arrays.append(("MOTOR", x / level(x) * 0.016))
print(f"motor: peak {abs(arrays[-1][1]).max():.3f}")

with open(output, "w", newline="\n") as f:
    f.write("// Made by tools/make_drive_samples.py (sources and authors there). Public domain (CC0 1.0). 44.1 kHz, 16 bits\n\n")
    for name, x in arrays:
        data = np.round(np.clip(x, -1, 1) * 32767).astype(int)
        f.write(f"static const short {name}[] = {{\n")
        for i in range(0, len(data), 24):
            f.write(",".join(map(str, data[i:i + 24])) + ",\n")
        f.write("};\n\n")
        print(f"{name}: {len(data) / RATE:.2f} s")
    f.write("// Loop while the head moves, start of the last step ringing alone, samples between two steps\n")
    f.write("static const struct { const short* data; int size, loop_start, loop_end, tail, period; } SEEKS[] = {\n")
    for i, (a, b, t, p) in enumerate(seeks):
        f.write(f"   {{ SEEK_{i}, sizeof(SEEK_{i}) / sizeof(short), {a}, {b}, {t}, {p} }},\n")
    f.write("};\n")
