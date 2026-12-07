#!/usr/bin/env python3
"""SRR-PS5: the title's pictures as BC7 DDS files, the format the PS5's own titles use for pic0/pic1
(sce_sys/pic0.dds and pic1.dds). The same header as
CrashWOC-PS5's: DX10, BC7_UNORM, one mip level.

  bc7.py IN.png OUT.dds        (any size that is a multiple of 4; 3840x2160 for pic0/pic1)

The encoder uses BC7 mode 6 only (one subset, 7-bit RGBA end points with a p-bit, 4-bit indices), with the end
points along each block's principal colour axis: a simple, fast encoder (numpy) that is good enough for
pictures, not a best-quality one. Pillow decodes the result (used to check it).
"""
import struct
import sys

import numpy as np

WEIGHTS = np.array([0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64], np.int32)


def _quantize(points):
    """8-bit end points (n, 4) -> 7-bit values and a p-bit each, whichever p-bit is closer."""
    best = None
    for p in (0, 1):
        q = np.clip(np.rint((points - p) / 2.0), 0, 127).astype(np.int32)
        err = (((q << 1) | p) - points) ** 2
        err = err.sum(axis=1)
        if best is None:
            best = (q, np.full(len(points), p, np.int32), err)
        else:
            better = err < best[2]
            best = (np.where(better[:, None], q, best[0]), np.where(better, p, best[1]), np.minimum(err, best[2]))
    return best[0], best[1]


def encode(rgba):
    """(h, w, 4) uint8 -> BC7 blocks as bytes (h and w multiples of 4)."""
    h, w, _ = rgba.shape
    if h % 4 or w % 4:
        raise ValueError('BC7: width and height must be multiples of 4')
    blocks = rgba.reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4).astype(np.float32)
    n = len(blocks)
    mean = blocks.mean(axis=1, keepdims=True)
    centred = blocks - mean
    # principal axis of the colours (RGB and alpha together), by power iteration on each block's covariance
    cov = np.einsum('nki,nkj->nij', centred, centred)
    axis = np.ones((n, 4), np.float32)
    for _ in range(8):
        axis = np.einsum('nij,nj->ni', cov, axis)
        axis /= np.maximum(np.linalg.norm(axis, axis=1, keepdims=True), 1e-12)
    proj = np.einsum('nki,ni->nk', centred, axis)
    lo = mean[:, 0] + axis * proj.min(axis=1, keepdims=True)
    hi = mean[:, 0] + axis * proj.max(axis=1, keepdims=True)
    q0, p0 = _quantize(np.clip(np.rint(lo), 0, 255))
    q1, p1 = _quantize(np.clip(np.rint(hi), 0, 255))
    e0 = (q0 << 1) | p0[:, None]
    e1 = (q1 << 1) | p1[:, None]
    # each pixel: the nearest of the 16 colours between the end points
    palette = ((64 - WEIGHTS)[None, :, None] * e0[:, None, :] + WEIGHTS[None, :, None] * e1[:, None, :] + 32) >> 6
    dist = ((blocks[:, :, None, :] - palette[:, None, :, :].astype(np.float32)) ** 2).sum(axis=3)
    index = dist.argmin(axis=2).astype(np.uint64)
    # the first pixel's index has an implicit top bit of 0: swap the end points where it would be 1
    swap = index[:, 0] >= 8
    q0, q1 = np.where(swap[:, None], q1, q0), np.where(swap[:, None], q0, q1)
    p0, p1 = np.where(swap, p1, p0), np.where(swap, p0, p1)
    index = np.where(swap[:, None], 15 - index, index)

    q0 = q0.astype(np.uint64)
    q1 = q1.astype(np.uint64)
    low = np.full(n, 1 << 6, np.uint64)  # mode 6
    bit = 7
    for channel in range(4):
        low |= q0[:, channel] << np.uint64(bit)
        low |= q1[:, channel] << np.uint64(bit + 7)
        bit += 14
    low |= p0.astype(np.uint64) << np.uint64(63)
    high = p1.astype(np.uint64)
    high |= index[:, 0] << np.uint64(1)
    for k in range(1, 16):
        high |= index[:, k] << np.uint64(4 + 4 * (k - 1))
    out = np.empty((n, 2), '<u8')
    out[:, 0] = low
    out[:, 1] = high
    return out.tobytes()


def dds(width, height, data):
    """DX10 DDS: BC7_UNORM, one mip level (the header of CrashWOC-PS5's pic0.dds/pic1.dds)."""
    header = struct.pack('<4s31I', b'DDS ', 124, 0xA1007, height, width, len(data), 1, 1, *([0] * 11),
                         32, 4, 0x30315844, 0, 0, 0, 0, 0, 0x1000, 0, 0, 0, 0)
    return header + struct.pack('<5I', 98, 3, 0, 1, 1) + data


def save(image, path):
    """A Pillow image -> path as a BC7 DDS."""
    rgba = np.asarray(image.convert('RGBA'), np.uint8)
    with open(path, 'wb') as out:
        out.write(dds(image.width, image.height, encode(rgba)))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__.strip().splitlines()[-1])
    from PIL import Image
    with Image.open(sys.argv[1]) as image:
        save(image, sys.argv[2])


if __name__ == '__main__':
    main()
