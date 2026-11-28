#!/usr/bin/env python3
"""Read the screenshots the DOS tests take: for each PNG file given, check its signature, decode it and print
"<file> <width> <height> <pixels that are not black>". Exits with status 1 if a file is not a PNG it can decode.
Handles what ScummVM's Image::writePNG writes: 8 bits a sample, palette, RGB or RGBA, not interlaced.

Usage: png-info.py <file> ...
"""
import struct
import sys
import zlib

SIGNATURE = b'\x89PNG\r\n\x1a\n'
CHANNELS = {2: 3, 3: 1, 6: 4}   # colour type: samples a pixel


def paeth(left, up, upLeft):
    estimate = left + up - upLeft
    toLeft, toUp, toUpLeft = abs(estimate - left), abs(estimate - up), abs(estimate - upLeft)
    if toLeft <= toUp and toLeft <= toUpLeft:
        return left
    return up if toUp <= toUpLeft else upLeft


def decode(path):
    data = open(path, 'rb').read()
    if data[:8] != SIGNATURE:
        raise ValueError('not a PNG file')
    pos, idat, palette = 8, b'', None
    width = height = colour = None
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b'IHDR':
            width, height, depth, colour, _, _, interlace = struct.unpack('>IIBBBBB', body)
            if depth != 8 or colour not in CHANNELS or interlace:
                raise ValueError('unsupported PNG (depth %d, colour type %d, interlace %d)' % (depth, colour, interlace))
        elif kind == b'PLTE':
            palette = body
        elif kind == b'IDAT':
            idat += body
        elif kind == b'IEND':
            break
    if width is None:
        raise ValueError('no IHDR chunk')
    raw = zlib.decompress(idat)
    bpp = CHANNELS[colour]
    stride = width * bpp
    if len(raw) != height * (stride + 1):
        raise ValueError('image data of %d bytes, not %d' % (len(raw), height * (stride + 1)))

    nonblack = 0
    prev = bytearray(stride)
    for row in range(height):
        kind = raw[row * (stride + 1)]
        line = bytearray(raw[row * (stride + 1) + 1:(row + 1) * (stride + 1)])
        for index in range(stride):
            left = line[index - bpp] if index >= bpp else 0
            up = prev[index]
            upLeft = prev[index - bpp] if index >= bpp else 0
            if kind == 1:
                line[index] = (line[index] + left) & 255
            elif kind == 2:
                line[index] = (line[index] + up) & 255
            elif kind == 3:
                line[index] = (line[index] + ((left + up) >> 1)) & 255
            elif kind == 4:
                line[index] = (line[index] + paeth(left, up, upLeft)) & 255
        for column in range(width):
            if colour == 3:
                if palette is None:
                    raise ValueError('a palette image without a PLTE chunk')
                rgb = palette[line[column] * 3:line[column] * 3 + 3]
            else:
                rgb = line[column * bpp:column * bpp + 3]
            if any(rgb):
                nonblack += 1
        prev = line
    return width, height, nonblack


def main():
    failed = False
    for path in sys.argv[1:]:
        try:
            width, height, nonblack = decode(path)
            print('%s %d %d %d' % (path, width, height, nonblack))
        except (OSError, ValueError, zlib.error, struct.error) as error:
            print('%s: %s' % (path, error))
            failed = True
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
