#!/usr/bin/env python3
# /// script
# requires-python = ">=3.9"
# dependencies = ["numpy", "matplotlib"]
# ///
"""
Draw the wavs sweep-test writes as spectrograms, to show aliasing.

    sweep-test /tmp/sweeps
    uv run utils/plot-sweeps.py /tmp/sweeps

Each foo.wav is drawn beside its foo-naive.wav, if there is one, into foo.png;
all of them together go into all-sweeps.png.
"""

import argparse
import struct
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np


# the standard wave module doesn't read float wavs
def read_wav(path):
    data = path.read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        sys.exit(f"{path} is not a wav file")
    rate = samples = None
    pos = 12
    while pos + 8 <= len(data):
        tag, size = data[pos : pos + 4], struct.unpack_from("<I", data, pos + 4)[0]
        body = data[pos + 8 : pos + 8 + size]
        if tag == b"fmt ":
            kind, channels, rate, _, _, bits = struct.unpack_from("<HHIIHH", body)
            if (kind, channels, bits) != (3, 1, 32):
                sys.exit(f"{path} is not a mono 32 bit float wav")
        elif tag == b"data":
            samples = np.frombuffer(body, dtype="<f4").astype(float)
        pos += 8 + size + size % 2
    if rate is None or samples is None:
        sys.exit(f"{path} has no fmt or data chunk")
    return rate, samples


def blackman_harris(n):
    # sidelobes 92dB down, so they don't pass for aliases
    t = 2 * np.pi * np.arange(n) / n
    return 0.35875 - 0.48829 * np.cos(t) + 0.14128 * np.cos(2 * t) - 0.01168 * np.cos(3 * t)


def spectrogram(samples, window_size, hop):
    """dB where 0 is a full scale sine; rows are frequency, columns are time"""
    window = blackman_harris(window_size)
    padded = np.pad(samples, window_size // 2)
    frames = np.lib.stride_tricks.sliding_window_view(padded, window_size)[::hop]
    # zero padded for a smoother picture
    spectrum = np.abs(np.fft.rfft(frames * window, 4 * window_size)) * 2 / window.sum()
    return 20 * np.log10(np.maximum(spectrum, 1e-10)).T


def draw(ax, path, args):
    rate, samples = read_wav(path)
    image = ax.imshow(
        spectrogram(samples, args.window, args.window // 8),
        origin="lower",
        aspect="auto",
        extent=(0, len(samples) / rate, 0, rate / 2000),
        cmap="inferno",
        vmin=args.floor,
        vmax=0,
        interpolation="bilinear",
    )
    ax.set_title(path.stem)
    ax.set_xlabel("seconds")
    ax.set_ylabel("kHz")
    return image


def draw_rows(rows, out, args):
    fig, axes = plt.subplots(
        len(rows), 2, figsize=(14, 4.5 * len(rows)), squeeze=False, layout="constrained"
    )
    for (path, naive), (left, right) in zip(rows, axes):
        image = draw(left, path, args)
        if naive.exists():
            draw(right, naive, args)
        else:
            right.set_axis_off()
        fig.colorbar(image, ax=[left, right], label="dB", pad=0.01)
    fig.savefig(out, dpi=args.dpi)
    plt.close(fig)
    print(out)


def main():
    parser = argparse.ArgumentParser(description="Draw sweep-test wavs as spectrograms")
    parser.add_argument("directory", type=Path, help="where sweep-test wrote its wavs")
    parser.add_argument("--window", type=int, default=1024, help="fft window in samples")
    parser.add_argument("--floor", type=float, default=-120, help="dB drawn as black")
    parser.add_argument("--dpi", type=int, default=110)
    args = parser.parse_args()
    if args.window < 8:
        parser.error("--window must be at least 8")
    if args.floor >= 0:
        parser.error("--floor must be below 0")

    paths = sorted(p for p in args.directory.glob("*.wav") if not p.stem.endswith("-naive"))
    if not paths:
        sys.exit(f"no wavs in {args.directory}; run sweep-test first")
    rows = [(p, p.with_name(p.stem + "-naive.wav")) for p in paths]
    for row in rows:
        draw_rows([row], row[0].with_suffix(".png"), args)
    draw_rows(rows, args.directory / "all-sweeps.png", args)


if __name__ == "__main__":
    main()
