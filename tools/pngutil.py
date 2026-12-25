#!/usr/bin/env python3
"""Minimal PNG writer/reader (stdlib only) used for icons and host screenshots."""
import struct, zlib

def write_png(path, width, height, rgba):
    """rgba: bytes/bytearray of length width*height*4."""
    assert len(rgba) == width * height * 4, (len(rgba), width, height)
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)
        raw.extend(rgba[y * stride:(y + 1) * stride])
    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)

def read_png(path):
    """Reads an 8-bit RGB/RGBA non-interlaced PNG. Returns (w,h,rgba_bytes)."""
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos = 8; idat = b""; w = h = 0; ctype = 6
    while pos < len(data):
        ln, tag = struct.unpack(">I4s", data[pos:pos + 8]); body = data[pos + 8:pos + 8 + ln]; pos += 12 + ln
        if tag == b"IHDR":
            w, h, bd, ctype, comp, filt, inter = struct.unpack(">IIBBBBB", body)
            assert bd == 8 and inter == 0 and ctype in (2, 6), (bd, ctype, inter)
        elif tag == b"IDAT":
            idat += body
    raw = zlib.decompress(idat)
    bpp = 4 if ctype == 6 else 3
    stride = w * bpp
    out = bytearray(w * h * 4)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        ft = raw[p]; p += 1
        row = bytearray(raw[p:p + stride]); p += stride
        if ft == 1:
            for i in range(bpp, stride): row[i] = (row[i] + row[i - bpp]) & 0xff
        elif ft == 2:
            for i in range(stride): row[i] = (row[i] + prev[i]) & 0xff
        elif ft == 3:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + ((a + prev[i]) >> 1)) & 0xff
        elif ft == 4:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]; c = prev[i - bpp] if i >= bpp else 0
                pa = abs(b - c); pb = abs(a - c); pc = abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[i] = (row[i] + pr) & 0xff
        prev = row
        if bpp == 4:
            out[y * w * 4:(y + 1) * w * 4] = row
        else:
            for x in range(w):
                o = (y * w + x) * 4
                out[o:o + 3] = row[x * 3:x * 3 + 3]; out[o + 3] = 255
    return w, h, bytes(out)
