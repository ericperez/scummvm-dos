/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */


#ifndef BACKENDS_GRAPHICS_DOS_VESAINFO_H
#define BACKENDS_GRAPHICS_DOS_VESAINFO_H

#include "common/endian.h"
#include "common/scummsys.h"
#include "graphics/pixelformat.h"

// The VESA BIOS Extension's information blocks, as dos-vesa.cpp reads them, and the arithmetic of
// display pages and memory banks. No DOS calls, so unit tested on the host.

/** VBE mode attributes (offset 0 of the mode information block) */
enum {
	kDosVesaModeSupported = 0x01,   ///< the mode works with the monitor and card
	kDosVesaModeGraphics  = 0x10,   ///< not a text mode
	kDosVesaModeLinear    = 0x80    ///< a linear framebuffer can be used (VBE 2.0)
};

/** VBE memory models (offset 0x1B of the mode information block) */
enum {
	kDosVesaPackedPixel = 4,        ///< one byte a pixel at 8 bits per pixel
	kDosVesaDirectColor = 6        ///< the color fields described at offset 0x1F
};

/** The fields of the VBE "mode information block" that the port uses. */
struct VesaModeInfo {
	uint16 attributes;          ///< kDosVesaMode* flags
	byte windowAAttributes;
	uint16 granularityKB;       ///< the steps a bank can start at
	uint16 windowSizeKB;        ///< the size of the window the bank is seen through
	uint16 windowASegment;
	uint16 pitch;               ///< bytes a scan line
	uint16 xResolution;
	uint16 yResolution;
	byte bitsPerPixel;
	byte memoryModel;           ///< kDosVesaPackedPixel, kDosVesaDirectColor, ...
	uint32 physBase;            ///< linear framebuffer address (VBE 2.0)
};

/**
 * Read the fields the port uses from a mode information block (VBE function 01h).
 *
 * @param block  the 256 bytes the BIOS filled in (little endian)
 * @param mi     filled in
 */
inline void dosVesaParseModeInfo(const byte *block, VesaModeInfo &mi) {
	mi.attributes = READ_LE_UINT16(block + 0x00);
	mi.windowAAttributes = block[0x02];
	mi.granularityKB = READ_LE_UINT16(block + 0x04);
	mi.windowSizeKB = READ_LE_UINT16(block + 0x06);
	mi.windowASegment = READ_LE_UINT16(block + 0x08);
	mi.pitch = READ_LE_UINT16(block + 0x10);
	mi.xResolution = READ_LE_UINT16(block + 0x12);
	mi.yResolution = READ_LE_UINT16(block + 0x14);
	mi.bitsPerPixel = block[0x19];
	mi.memoryModel = block[0x1B];
	mi.physBase = READ_LE_UINT32(block + 0x28);
}

/** Is this a graphics mode the card and monitor can show? */
inline bool dosVesaIsUsableGraphicsMode(const VesaModeInfo &mi) {
	return (mi.attributes & kDosVesaModeSupported) && (mi.attributes & kDosVesaModeGraphics);
}

/** Is this a usable mode of 256 colors, one byte a pixel? */
inline bool dosVesaIs256ColorMode(const VesaModeInfo &mi) {
	return dosVesaIsUsableGraphicsMode(mi) && mi.bitsPerPixel == 8 && mi.memoryModel == kDosVesaPackedPixel;
}

/** Is this a usable "high color" mode of two bytes a pixel? */
inline bool dosVesaIsHighColorMode(const VesaModeInfo &mi) {
	return dosVesaIsUsableGraphicsMode(mi) && mi.memoryModel == kDosVesaDirectColor &&
	       (mi.bitsPerPixel == 15 || mi.bitsPerPixel == 16);
}

/** Is this a usable "true color" mode of three or four bytes a pixel? */
inline bool dosVesaIsTrueColorMode(const VesaModeInfo &mi) {
	return dosVesaIsUsableGraphicsMode(mi) && mi.memoryModel == kDosVesaDirectColor &&
	       (mi.bitsPerPixel == 24 || mi.bitsPerPixel == 32);
}

/** Bytes a pixel of a mode of this many bits a pixel (15 takes two) */
inline int dosVesaBytesPerPixel(int bitsPerPixel) {
	return (bitsPerPixel + 7) / 8;
}

/** Does the mode have a linear framebuffer the port can map? */
inline bool dosVesaHasLinearFramebuffer(const VesaModeInfo &mi) {
	return (mi.attributes & kDosVesaModeLinear) && mi.physBase != 0;
}

/**
 * The color fields of a direct color mode, from its mode information block. A BIOS that
 * does not describe them gets the usual layouts: 8-8-8 at 24 and 32 bits, 5-6-5 at 16, 5-5-5 at 15.
 *
 * @param block  the mode information block
 * @param bits   the mode's bits per pixel
 * @param rs, rp, gs, gp, bs, bp  set to the size and position of the red, green and blue fields
 * @return whether each field has 5 to 8 bits, which the port can convert to
 */
inline bool dosVesaDirectFields(const byte *block, byte bits, byte &rs, byte &rp, byte &gs, byte &gp, byte &bs, byte &bp) {
	rs = block[0x1F];
	rp = block[0x20];
	gs = block[0x21];
	gp = block[0x22];
	bs = block[0x23];
	bp = block[0x24];

	if (!rs && !gs && !bs) {
		// A BIOS that does not describe the fields: the usual layouts
		if (bits == 24 || bits == 32) {
			rs = 8;
			rp = 16;
			gs = 8;
			gp = 8;
			bs = 8;
			bp = 0;
		} else if (bits == 16) {
			rs = 5;
			rp = 11;
			gs = 6;
			gp = 5;
			bs = 5;
			bp = 0;
		} else {
			rs = 5;
			rp = 10;
			gs = 5;
			gp = 5;
			bs = 5;
			bp = 0;
		}
	}
	return rs >= 5 && gs >= 5 && bs >= 5 && rs <= 8 && gs <= 8 && bs <= 8;
}

/**
 * The linear address of a real mode far pointer (segment:offset), as the VBE information
 * block gives the list of mode numbers.
 */
inline uint32 dosVesaRealPointer(uint32 farPointer) {
	return ((farPointer >> 16) << 4) + (farPointer & 0xFFFF);
}

/**
 * The video memory of the card, from the VBE information block (VBE function 00h).
 *
 * @param block  the information block, after its "VESA" signature was checked
 * @return the memory in KB
 */
inline int dosVesaMemoryKB(const byte *block) {
	return READ_LE_UINT16(block + 18) * 64;
}

/**
 * How many screens of a size the card's memory holds, for page flipping.
 *
 * @param memoryKB  the card's video memory; 0 if unknown
 * @param pitch     bytes a scan line
 * @param height    scan lines a screen
 * @param limit     the most pages wanted
 * @return 1 to limit; 1 when fewer than two fit, or when the memory is unknown
 */
inline int dosVesaPages(int memoryKB, int pitch, int height, int limit) {
	if (limit < 2)
		return 1;
	const unsigned long page = (unsigned long)pitch * height;
	if (memoryKB <= 0 || page == 0)
		return 1;
	const unsigned long n = (unsigned long)memoryKB * 1024 / page;
	if (n < 2)
		return 1;
	return n > (unsigned long)limit ? limit : (int)n;
}

/**
 * Where a run of bytes of video memory starts in a banked mode, and how much of it the
 * window shows from there.
 *
 * @param offset       where the run starts in video memory
 * @param left         its length
 * @param granularity  the steps a bank can start at, in bytes
 * @param windowSize   the size of the window, in bytes
 * @param bank         set to the bank to switch to (in steps of the granularity)
 * @param inWindow     set to where the run starts in the window
 * @return the bytes that can be copied before the next bank is needed, at most left
 */
inline uint dosVesaBankSpan(unsigned long offset, uint left, uint granularity, uint windowSize, uint &bank, uint &inWindow) {
	bank = offset / granularity;
	inWindow = offset - (unsigned long)bank * granularity;
	const uint room = windowSize - inWindow;
	return left < room ? left : room;
}

/** A direct color mode (15, 16, 24 or 32 bits a pixel), with the card's layout of its color fields */
struct VesaDirectMode {
	uint16 width, height;
	byte bpp;                          ///< bits a pixel: 15, 16, 24 or 32
	uint16 pitch;                      ///< bytes a scan line
	byte redSize, redPos;
	byte greenSize, greenPos;
	byte blueSize, bluePos;
	bool linear;                       ///< the card offers a linear framebuffer for it
};

/**
 * The pixel format of a direct color mode. In a 32-bit mode with 8-bit fields, the byte the
 * color fields leave free is given as alpha, which the card ignores: the format then matches
 * the 8888 ones engines ask for, and the converters have fast paths for those.
 */
inline Graphics::PixelFormat dosVesaModeFormat(const VesaDirectMode &mode) {
	const int bytesPerPixel = dosVesaBytesPerPixel(mode.bpp);
	byte alphaSize = 0, alphaPos = 0;
	if (bytesPerPixel == 4 && mode.redSize == 8 && mode.greenSize == 8 && mode.blueSize == 8 &&
	        mode.redPos % 8 == 0 && mode.greenPos % 8 == 0 && mode.bluePos % 8 == 0) {
		alphaSize = 8;
		alphaPos = 0 + 8 + 16 + 24 - mode.redPos - mode.greenPos - mode.bluePos;
	}
	return Graphics::PixelFormat(bytesPerPixel, mode.redSize, mode.greenSize, mode.blueSize, alphaSize,
	                             mode.redPos, mode.greenPos, mode.bluePos, alphaPos);
}

/**
 * The format offered to engines for a direct color mode: a 24-bit mode's as 32 bits (its free byte as alpha), which
 * the screen is converted from. ScummVM's screenshots and thumbnails take 1, 2 or 4 bytes a pixel, not 3.
 */
inline Graphics::PixelFormat dosVesaEngineFormat(const VesaDirectMode &mode) {
	const Graphics::PixelFormat format = dosVesaModeFormat(mode);
	if (format.bytesPerPixel != 3 || mode.redSize != 8 || mode.greenSize != 8 || mode.blueSize != 8)
		return format;
	return Graphics::PixelFormat(4, 8, 8, 8, 8, mode.redPos, mode.greenPos, mode.bluePos,
	                             0 + 8 + 16 + 24 - mode.redPos - mode.greenPos - mode.bluePos);
}

/**
 * Whether a 32-bit format becomes a 24-bit one by dropping its free byte: the same 8-bit fields at the same places.
 */
inline bool dosVesaDrops32To24(const Graphics::PixelFormat &from, const Graphics::PixelFormat &to) {
	return from.bytesPerPixel == 4 && to.bytesPerPixel == 3 && from.rLoss == 0 && from.gLoss == 0 && from.bLoss == 0 &&
	       to.rLoss == 0 && to.gLoss == 0 && to.bLoss == 0 &&
	       from.rShift == to.rShift && from.gShift == to.gShift && from.bShift == to.bShift;
}

/** Copies 32-bit pixels to 24-bit ones of the same layout (dosVesaDrops32To24()), dropping the free byte. */
inline void dosVesaCopy32To24(byte *dst, const byte *src, int count) {
	for (int index = 0; index < count; index++) {
		dst[index * 3 + 0] = src[index * 4 + 0];
		dst[index * 3 + 1] = src[index * 4 + 1];
		dst[index * 3 + 2] = src[index * 4 + 2];
	}
}

/**
 * Where a mode's format comes in the list offered to engines, which take the first one they can use: 32-bit,
 * 16-bit 565, other 16-bit, then 24-bit (offered as 32 bits), as converting every frame to 24 bits is slow.
 */
inline int dosVesaEngineFormatRank(const VesaDirectMode &mode) {
	switch (dosVesaBytesPerPixel(mode.bpp)) {
	case 4:
		return 0;
	case 2:
		return mode.greenSize == 6 ? 1 : 2;
	default:
		return 3;
	}
}

/**
 * The mode for a game screen of a direct color format: the smallest that holds it, first among
 * the modes in the game's own format, then those with as many bytes a pixel, then (for a game of
 * three or four bytes a pixel) the other true color ones, and last the high color ones, which it
 * is converted to. A high color game never gets a true color mode. Of two modes of a size, the one
 * with more green bits (565 ahead of 555) wins.
 *
 * @return whether a mode was found; best is set to it
 */
inline bool dosPickDirectMode(const VesaDirectMode *modes, int count, uint gameW, uint gameH,
                              const Graphics::PixelFormat &format, uint maxW, uint maxH, VesaDirectMode &best) {
	const bool trueColorGame = format.bytesPerPixel >= 3;
	bool found = false;
	for (int pass = 0; pass < 4 && !found; pass++) {
		for (int index = 0; index < count; index++) {
			const VesaDirectMode &mode = modes[index];
			const Graphics::PixelFormat modeFormat = dosVesaModeFormat(mode);
			const bool trueColorMode = modeFormat.bytesPerPixel >= 3;
			if (pass == 0 && !(modeFormat == format))
				continue;
			if (pass == 1 && modeFormat.bytesPerPixel != format.bytesPerPixel)
				continue;
			if (pass <= 2 && trueColorMode != trueColorGame)
				continue;
			if (pass == 3 && (!trueColorGame || trueColorMode))
				continue;
			if (mode.width > maxW || mode.height > maxH || mode.width < gameW || mode.height < gameH)
				continue;

			const long area = (long)mode.width * mode.height;
			const long bestArea = found ? (long)best.width * best.height : 0;
			if (!found || area < bestArea || (area == bestArea && mode.greenSize > best.greenSize)) {
				found = true;
				best = mode;
			}
		}
	}
	return found;
}

/**
 * The mode for a direct color game and the whole multiple it is shown at: 1x in the mode dosPickDirectMode()
 * gives, unless that mode is at least twice as wide as the game (the card has no mode near the game's size);
 * then 2x, in the smallest mode that holds the game doubled, if one does.
 *
 * @return the multiple, 1 or 2; 0 if no mode holds the game
 */
inline int dosPickDirectModeAndScale(const VesaDirectMode *modes, int count, uint gameW, uint gameH,
                                     const Graphics::PixelFormat &format, uint maxW, uint maxH, VesaDirectMode &best) {
	if (!dosPickDirectMode(modes, count, gameW, gameH, format, maxW, maxH, best))
		return 0;

	VesaDirectMode doubled;
	if (best.width >= gameW * 2 && dosPickDirectMode(modes, count, gameW * 2, gameH * 2, format, maxW, maxH, doubled)) {
		best = doubled;
		return 2;
	}
	return 1;
}

#endif
