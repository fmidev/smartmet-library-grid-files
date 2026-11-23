#!/usr/bin/env python3
"""Generates the PNG packed (data representation template 5.41) GRIB2 fixtures.

The FMI ecCodes build has no PNG support, so the fixtures are made from the simple packed
16-bit fixtures: the packed values are stored unchanged as the pixels of a 16-bit greyscale PNG
image and only the template number of section 5 is changed. The reference values are therefore
the ecCodes references of the simple packed fixtures. As in the NCEP g2 library, a field with a
bitmap stores only the points the bitmap marks present, as an image with one row.

  ./make_png.py      (in this directory)
"""
import struct
import zlib


def chunk(kind, data):
    return (struct.pack(">I", len(data)) + kind + data +
            struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))


def png16(width, height, pixels):
    assert len(pixels) == 2 * width * height
    rows = b"".join(b"\0" + pixels[2 * width * j:2 * width * (j + 1)] for j in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 16, 0, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def convert(source, target, ni, nj):
    grib = open(source + ".grib", "rb").read()
    total = struct.unpack(">Q", grib[8:16])[0]
    pos = 16
    body = b""
    while pos < total - 4:
        length = struct.unpack(">I", grib[pos:pos + 4])[0]
        section = grib[pos:pos + length]
        pos += length
        if section[4] == 5:
            assert struct.unpack(">H", section[9:11])[0] == 0 and section[19] == 16
            values = struct.unpack(">I", section[5:9])[0]
            section = section[:9] + struct.pack(">H", 41) + section[11:]
        elif section[4] == 7:
            pixels = section[5:5 + 2 * values]
            image = png16(ni, nj, pixels) if values == ni * nj else png16(values, 1, pixels)
            section = struct.pack(">IB", 5 + len(image), 7) + image
        body += section
    out = grib[:8] + struct.pack(">Q", 16 + len(body) + 4) + body + b"7777"
    open(target + ".grib", "wb").write(out)
    ref = open(source + ".ref").read().replace("packingType=grid_simple", "packingType=grid_png")
    open(target + ".ref", "w").write(ref)


convert("grib2_regular_ll_simple", "grib2_regular_ll_png", 16, 12)
convert("grib2_regular_ll_bitmap", "grib2_regular_ll_bitmap_png", 16, 12)
