#!/usr/bin/env python3
"""Read the screenshots the DOS tests take: for each PNG file given, check its signature, decode it and print
"<file> <width> <height> <pixels that are not black> <black rows at the top>". Exits with status 1 if a file
is not a PNG it can decode. With --pixel X Y, prints "<file> <red> <green> <blue>" of that pixel instead.
Handles what ScummVM's Image::writePNG writes: 8 bits a sample, palette, RGB or RGBA, not interlaced.

Usage: png-info.py [--pixel X Y] <file> ...
"""
import struct
import sys
import zlib

SIGNATURE = b'\x89PNG\r\n\x1a\n'
CHANNELS = {2: 3, 3: 1, 6: 4}   # color type: samples a pixel


def paeth(left, up, upLeft):
    estimate = left + up - upLeft
    toLeft, toUp, toUpLeft = abs(estimate - left), abs(estimate - up), abs(estimate - upLeft)
    if toLeft <= toUp and toLeft <= toUpLeft:
        return left
    return up if toUp <= toUpLeft else upLeft


def decode(path, pixel=None):
    data = open(path, 'rb').read()
    if data[:8] != SIGNATURE:
        raise ValueError('not a PNG file')
    pos, idat, palette = 8, b'', None
    width = height = color = None
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b'IHDR':
            width, height, depth, color, _, _, interlace = struct.unpack('>IIBBBBB', body)
            if depth != 8 or color not in CHANNELS or interlace:
                raise ValueError('unsupported PNG (depth %d, color type %d, interlace %d)' % (depth, color, interlace))
        elif kind == b'PLTE':
            palette = body
        elif kind == b'IDAT':
            idat += body
        elif kind == b'IEND':
            break
    if width is None:
        raise ValueError('no IHDR chunk')
    raw = zlib.decompress(idat)
    bpp = CHANNELS[color]
    stride = width * bpp
    if len(raw) != height * (stride + 1):
        raise ValueError('image data of %d bytes, not %d' % (len(raw), height * (stride + 1)))

    nonblack = 0
    blackRows = 0
    picked = None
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
        rowNonblack = nonblack
        for column in range(width):
            if color == 3:
                if palette is None:
                    raise ValueError('a palette image without a PLTE chunk')
                rgb = palette[line[column] * 3:line[column] * 3 + 3]
            else:
                rgb = line[column * bpp:column * bpp + 3]
            if pixel == (column, row):
                picked = tuple(rgb)
            if any(rgb):
                nonblack += 1
        if nonblack == rowNonblack and blackRows == row:
            blackRows += 1
        prev = line
    if pixel is not None:
        if picked is None:
            raise ValueError('no pixel at %d,%d in a %dx%d picture' % (pixel[0], pixel[1], width, height))
        return picked
    return width, height, nonblack, blackRows


def main():
    failed = False
    paths = sys.argv[1:]
    pixel = None
    if paths[:1] == ['--pixel']:
        pixel = (int(paths[1]), int(paths[2]))
        paths = paths[3:]
    for path in paths:
        try:
            if pixel is not None:
                red, green, blue = decode(path, pixel)
                print('%s %d %d %d' % (path, red, green, blue))
                continue
            width, height, nonblack, blackRows = decode(path)
            print('%s %d %d %d %d' % (path, width, height, nonblack, blackRows))
        except (OSError, ValueError, zlib.error, struct.error) as error:
            print('%s: %s' % (path, error))
            failed = True
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
