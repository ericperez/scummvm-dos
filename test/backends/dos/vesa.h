#include <cxxtest/TestSuite.h>

#include "backends/graphics/dos/dos-vesainfo.h"

/**
 * The VESA BIOS Extension blocks as the DOS port reads them: the fields of a mode, which modes it can
 * use, the color fields and pixel formats of direct color modes and which one a game gets, how many
 * display pages fit in video memory, and the banks a run of bytes crosses when there is no linear
 * framebuffer. See dos-vesainfo.h.
 */
class DosVesaTestSuite : public CxxTest::TestSuite {
public:
	void setUp() {
		memset(_block, 0, sizeof(_block));
	}

	void test_mode_information_block_fields() {
		// A 640x480 256 color mode of an S3 card: 64 KB banks at A000, linear framebuffer at E0000000
		WRITE_LE_UINT16(_block + 0x00, 0x009B);
		_block[0x02] = 0x07;
		WRITE_LE_UINT16(_block + 0x04, 64);
		WRITE_LE_UINT16(_block + 0x06, 64);
		WRITE_LE_UINT16(_block + 0x08, 0xA000);
		WRITE_LE_UINT16(_block + 0x10, 640);
		WRITE_LE_UINT16(_block + 0x12, 640);
		WRITE_LE_UINT16(_block + 0x14, 480);
		_block[0x19] = 8;
		_block[0x1B] = 4;
		WRITE_LE_UINT32(_block + 0x28, 0xE0000000);

		VesaModeInfo mi;
		dosVesaParseModeInfo(_block, mi);
		TS_ASSERT_EQUALS(mi.attributes, 0x009B);
		TS_ASSERT_EQUALS(mi.windowAAttributes, 0x07);
		TS_ASSERT_EQUALS(mi.granularityKB, 64);
		TS_ASSERT_EQUALS(mi.windowSizeKB, 64);
		TS_ASSERT_EQUALS(mi.windowASegment, 0xA000);
		TS_ASSERT_EQUALS(mi.pitch, 640);
		TS_ASSERT_EQUALS(mi.xResolution, 640);
		TS_ASSERT_EQUALS(mi.yResolution, 480);
		TS_ASSERT_EQUALS(mi.bitsPerPixel, 8);
		TS_ASSERT_EQUALS(mi.memoryModel, 4);
		TS_ASSERT_EQUALS(mi.physBase, 0xE0000000u);
		TS_ASSERT(dosVesaIs256ColorMode(mi));
		TS_ASSERT(dosVesaHasLinearFramebuffer(mi));
		TS_ASSERT(!dosVesaIsHighColorMode(mi));
	}

	void test_the_block_is_little_endian_byte_by_byte() {
		_block[0x12] = 0x20;   // 800 = 0x0320
		_block[0x13] = 0x03;
		_block[0x28] = 0x00;
		_block[0x29] = 0x00;
		_block[0x2A] = 0x00;
		_block[0x2B] = 0xFD;
		VesaModeInfo mi;
		dosVesaParseModeInfo(_block, mi);
		TS_ASSERT_EQUALS(mi.xResolution, 800);
		TS_ASSERT_EQUALS(mi.physBase, 0xFD000000u);
	}

	void test_modes_that_cannot_be_used() {
		VesaModeInfo mi = mode256();
		TS_ASSERT(dosVesaIs256ColorMode(mi));

		mi.attributes = kDosVesaModeGraphics;               // not supported by the monitor or card
		TS_ASSERT(!dosVesaIs256ColorMode(mi));
		mi.attributes = kDosVesaModeSupported;              // a text mode
		TS_ASSERT(!dosVesaIs256ColorMode(mi));

		mi = mode256();
		mi.memoryModel = 3;                                 // 8 bits but planar
		TS_ASSERT(!dosVesaIs256ColorMode(mi));
		mi = mode256();
		mi.bitsPerPixel = 4;                                // 16 colors
		TS_ASSERT(!dosVesaIs256ColorMode(mi));
	}

	void test_high_color_modes() {
		VesaModeInfo mi = mode256();
		mi.memoryModel = kDosVesaDirectColor;
		mi.bitsPerPixel = 16;
		TS_ASSERT(dosVesaIsHighColorMode(mi));
		TS_ASSERT(!dosVesaIs256ColorMode(mi));
		mi.bitsPerPixel = 15;
		TS_ASSERT(dosVesaIsHighColorMode(mi));
		mi.bitsPerPixel = 24;                               // three bytes a pixel
		TS_ASSERT(!dosVesaIsHighColorMode(mi));
		mi.bitsPerPixel = 32;
		TS_ASSERT(!dosVesaIsHighColorMode(mi));
		mi.bitsPerPixel = 16;
		mi.memoryModel = kDosVesaPackedPixel;
		TS_ASSERT(!dosVesaIsHighColorMode(mi));
		mi.memoryModel = kDosVesaDirectColor;
		mi.attributes = kDosVesaModeGraphics;
		TS_ASSERT(!dosVesaIsHighColorMode(mi));
	}

	void test_true_color_modes() {
		VesaModeInfo mi = mode256();
		mi.memoryModel = kDosVesaDirectColor;
		mi.bitsPerPixel = 32;
		TS_ASSERT(dosVesaIsTrueColorMode(mi));
		TS_ASSERT(!dosVesaIsHighColorMode(mi));
		mi.bitsPerPixel = 24;                               // three bytes a pixel
		TS_ASSERT(dosVesaIsTrueColorMode(mi));
		mi.bitsPerPixel = 16;
		TS_ASSERT(!dosVesaIsTrueColorMode(mi));
		mi.bitsPerPixel = 15;
		TS_ASSERT(!dosVesaIsTrueColorMode(mi));
		mi.bitsPerPixel = 32;
		mi.memoryModel = kDosVesaPackedPixel;
		TS_ASSERT(!dosVesaIsTrueColorMode(mi));
		mi.memoryModel = kDosVesaDirectColor;
		mi.attributes = kDosVesaModeGraphics;               // not supported by the monitor or card
		TS_ASSERT(!dosVesaIsTrueColorMode(mi));
	}

	void test_bytes_a_pixel() {
		TS_ASSERT_EQUALS(dosVesaBytesPerPixel(8), 1);
		TS_ASSERT_EQUALS(dosVesaBytesPerPixel(15), 2);
		TS_ASSERT_EQUALS(dosVesaBytesPerPixel(16), 2);
		TS_ASSERT_EQUALS(dosVesaBytesPerPixel(24), 3);
		TS_ASSERT_EQUALS(dosVesaBytesPerPixel(32), 4);
	}

	void test_a_linear_framebuffer_needs_the_flag_and_an_address() {
		VesaModeInfo mi = mode256();
		TS_ASSERT(dosVesaHasLinearFramebuffer(mi));
		mi.physBase = 0;                                    // a VBE 1.2 BIOS sets the flag without one
		TS_ASSERT(!dosVesaHasLinearFramebuffer(mi));
		mi = mode256();
		mi.attributes &= ~kDosVesaModeLinear;
		TS_ASSERT(!dosVesaHasLinearFramebuffer(mi));
	}

	void test_color_fields_the_bios_describes() {
		setFields(5, 11, 6, 5, 5, 0);
		byte rs, rp, gs, gp, bs, bp;
		TS_ASSERT(dosVesaDirectFields(_block, 16, rs, rp, gs, gp, bs, bp));
		TS_ASSERT_EQUALS(rs, 5);
		TS_ASSERT_EQUALS(rp, 11);
		TS_ASSERT_EQUALS(gs, 6);
		TS_ASSERT_EQUALS(gp, 5);
		TS_ASSERT_EQUALS(bs, 5);
		TS_ASSERT_EQUALS(bp, 0);

		setFields(5, 0, 5, 5, 5, 10);                     // blue on top: BGR555
		TS_ASSERT(dosVesaDirectFields(_block, 15, rs, rp, gs, gp, bs, bp));
		TS_ASSERT_EQUALS(rp, 0);
		TS_ASSERT_EQUALS(bp, 10);
	}

	void test_color_fields_the_bios_leaves_out() {
		byte rs, rp, gs, gp, bs, bp;
		TS_ASSERT(dosVesaDirectFields(_block, 16, rs, rp, gs, gp, bs, bp)); // RGB565
		TS_ASSERT_EQUALS(rs, 5);
		TS_ASSERT_EQUALS(rp, 11);
		TS_ASSERT_EQUALS(gs, 6);
		TS_ASSERT_EQUALS(gp, 5);
		TS_ASSERT_EQUALS(bs, 5);
		TS_ASSERT_EQUALS(bp, 0);

		TS_ASSERT(dosVesaDirectFields(_block, 15, rs, rp, gs, gp, bs, bp)); // RGB555
		TS_ASSERT_EQUALS(rs, 5);
		TS_ASSERT_EQUALS(rp, 10);
		TS_ASSERT_EQUALS(gs, 5);
		TS_ASSERT_EQUALS(gp, 5);
		TS_ASSERT_EQUALS(bs, 5);
		TS_ASSERT_EQUALS(bp, 0);
	}

	void test_true_color_fields_the_bios_leaves_out() {
		byte rs, rp, gs, gp, bs, bp;
		const byte depths[] = { 24, 32 };
		for (uint index = 0; index < ARRAYSIZE(depths); index++) {
			TS_ASSERT(dosVesaDirectFields(_block, depths[index], rs, rp, gs, gp, bs, bp)); // RGB888
			TS_ASSERT_EQUALS(rs, 8);
			TS_ASSERT_EQUALS(rp, 16);
			TS_ASSERT_EQUALS(gs, 8);
			TS_ASSERT_EQUALS(gp, 8);
			TS_ASSERT_EQUALS(bs, 8);
			TS_ASSERT_EQUALS(bp, 0);
		}

		setFields(8, 0, 8, 8, 8, 16);                     // blue on top: BGR888, as the BIOS describes it
		TS_ASSERT(dosVesaDirectFields(_block, 32, rs, rp, gs, gp, bs, bp));
		TS_ASSERT_EQUALS(rp, 0);
		TS_ASSERT_EQUALS(bp, 16);
	}

	void test_color_fields_the_port_cannot_convert_to() {
		byte rs, rp, gs, gp, bs, bp;
		setFields(4, 8, 4, 4, 4, 0);                      // 12-bit color
		TS_ASSERT(!dosVesaDirectFields(_block, 16, rs, rp, gs, gp, bs, bp));
		setFields(9, 18, 9, 9, 9, 0);                     // more than 8 bits a field
		TS_ASSERT(!dosVesaDirectFields(_block, 16, rs, rp, gs, gp, bs, bp));
		setFields(8, 16, 8, 8, 8, 0);                     // 8 bits each is still fine
		TS_ASSERT(dosVesaDirectFields(_block, 16, rs, rp, gs, gp, bs, bp));
		setFields(5, 11, 0, 5, 5, 0);                     // a field missing, the others described
		TS_ASSERT(!dosVesaDirectFields(_block, 16, rs, rp, gs, gp, bs, bp));
	}

	void test_pixel_formats_of_direct_color_modes() {
		// 32-bit: the byte the colors leave free is alpha, so the format is the usual ARGB8888
		TS_ASSERT_EQUALS(dosVesaModeFormat(directMode(640, 480, 32, 8, 16, 8, 8, 8, 0)),
		                 Graphics::PixelFormat(4, 8, 8, 8, 8, 16, 8, 0, 24));
		TS_ASSERT_EQUALS(dosVesaModeFormat(directMode(640, 480, 32, 8, 0, 8, 8, 8, 16)),   // ABGR8888
		                 Graphics::PixelFormat(4, 8, 8, 8, 8, 0, 8, 16, 24));
		TS_ASSERT_EQUALS(dosVesaModeFormat(directMode(640, 480, 32, 8, 24, 8, 16, 8, 8)),  // RGBA8888
		                 Graphics::PixelFormat(4, 8, 8, 8, 8, 24, 16, 8, 0));
		// 24-bit has no free byte; 16 and 15 bit are as the card lays them out
		TS_ASSERT_EQUALS(dosVesaModeFormat(directMode(640, 480, 24, 8, 16, 8, 8, 8, 0)),
		                 Graphics::PixelFormat(3, 8, 8, 8, 0, 16, 8, 0, 0));
		TS_ASSERT_EQUALS(dosVesaModeFormat(directMode(640, 480, 16, 5, 11, 6, 5, 5, 0)),
		                 Graphics::PixelFormat(2, 5, 6, 5, 0, 11, 5, 0, 0));
		TS_ASSERT_EQUALS(dosVesaModeFormat(directMode(640, 480, 15, 5, 10, 5, 5, 5, 0)),
		                 Graphics::PixelFormat(2, 5, 5, 5, 0, 10, 5, 0, 0));
	}

	void test_engines_are_offered_32_bits_for_a_24_bit_mode() {
		TS_ASSERT_EQUALS(dosVesaEngineFormat(directMode(640, 480, 24, 8, 16, 8, 8, 8, 0)),
		                 Graphics::PixelFormat(4, 8, 8, 8, 8, 16, 8, 0, 24));
		TS_ASSERT_EQUALS(dosVesaEngineFormat(directMode(640, 480, 24, 8, 0, 8, 8, 8, 16)),
		                 Graphics::PixelFormat(4, 8, 8, 8, 8, 0, 8, 16, 24));
		// The other depths as the card lays them out
		TS_ASSERT_EQUALS(dosVesaEngineFormat(directMode(640, 480, 32, 8, 16, 8, 8, 8, 0)),
		                 Graphics::PixelFormat(4, 8, 8, 8, 8, 16, 8, 0, 24));
		TS_ASSERT_EQUALS(dosVesaEngineFormat(directMode(640, 480, 16, 5, 11, 6, 5, 5, 0)),
		                 Graphics::PixelFormat(2, 5, 6, 5, 0, 11, 5, 0, 0));
	}

	void test_engines_are_offered_16_bits_before_a_converted_24_bit_mode() {
		const int argb32 = dosVesaEngineFormatRank(directMode(640, 480, 32, 8, 16, 8, 8, 8, 0));
		const int rgb565 = dosVesaEngineFormatRank(directMode(640, 480, 16, 5, 11, 6, 5, 5, 0));
		const int rgb555 = dosVesaEngineFormatRank(directMode(640, 480, 15, 5, 10, 5, 5, 5, 0));
		const int rgb24 = dosVesaEngineFormatRank(directMode(640, 480, 24, 8, 16, 8, 8, 8, 0));
		TS_ASSERT_LESS_THAN(argb32, rgb565);
		TS_ASSERT_LESS_THAN(rgb565, rgb555);
		TS_ASSERT_LESS_THAN(rgb555, rgb24);
		TS_ASSERT_EQUALS(rgb24, 3);
	}

	void test_32_bit_pixels_are_copied_to_24_bits() {
		const Graphics::PixelFormat argb(4, 8, 8, 8, 8, 16, 8, 0, 24);
		const Graphics::PixelFormat rgb24(3, 8, 8, 8, 0, 16, 8, 0, 0);
		TS_ASSERT(dosVesaDrops32To24(argb, rgb24));
		TS_ASSERT(!dosVesaDrops32To24(Graphics::PixelFormat(4, 8, 8, 8, 8, 24, 16, 8, 0), rgb24));  // RGBA8888
		TS_ASSERT(!dosVesaDrops32To24(argb, Graphics::PixelFormat(3, 8, 8, 8, 0, 0, 8, 16, 0)));   // BGR
		TS_ASSERT(!dosVesaDrops32To24(argb, Graphics::PixelFormat(2, 5, 6, 5, 0, 11, 5, 0, 0)));

		const uint32 pixels[] = { argb.ARGBToColor(255, 0x12, 0x34, 0x56), argb.ARGBToColor(0, 0xFE, 0x01, 0x80) };
		byte converted[7] = { 0, 0, 0, 0, 0, 0, 0xAA };
		dosVesaCopy32To24(converted, (const byte *)pixels, 2);
		for (int index = 0; index < 2; index++) {
			uint32 color = converted[index * 3] | converted[index * 3 + 1] << 8 | converted[index * 3 + 2] << 16;
			uint8 red, green, blue, expectedRed, expectedGreen, expectedBlue;
			rgb24.colorToRGB(color, red, green, blue);
			argb.colorToRGB(pixels[index], expectedRed, expectedGreen, expectedBlue);
			TS_ASSERT_EQUALS(red, expectedRed);
			TS_ASSERT_EQUALS(green, expectedGreen);
			TS_ASSERT_EQUALS(blue, expectedBlue);
		}
		TS_ASSERT_EQUALS(converted[6], 0xAA);  // nothing written past the last pixel
	}

	void test_a_true_color_game_gets_the_smallest_true_color_mode() {
		const VesaDirectMode modes[] = {
			directMode(640, 480, 16, 5, 11, 6, 5, 5, 0),
			directMode(640, 480, 32, 8, 16, 8, 8, 8, 0),
			directMode(320, 240, 32, 8, 16, 8, 8, 8, 0),
			directMode(320, 240, 16, 5, 11, 6, 5, 5, 0)
		};
		const Graphics::PixelFormat gameRGBA8888(4, 8, 8, 8, 8, 24, 16, 8, 0);
		VesaDirectMode best;
		TS_ASSERT(dosPickDirectMode(modes, ARRAYSIZE(modes), 320, 240, gameRGBA8888, 1600, 1200, best));
		TS_ASSERT_EQUALS(best.width, 320);
		TS_ASSERT_EQUALS(best.bpp, 32);

		// Too big for 320x240
		TS_ASSERT(dosPickDirectMode(modes, ARRAYSIZE(modes), 400, 300, gameRGBA8888, 1600, 1200, best));
		TS_ASSERT_EQUALS(best.width, 640);
		TS_ASSERT_EQUALS(best.bpp, 32);

		// Nothing holds it
		TS_ASSERT(!dosPickDirectMode(modes, ARRAYSIZE(modes), 800, 600, gameRGBA8888, 1600, 1200, best));
	}

	void test_a_true_color_game_prefers_its_own_format_then_its_bytes_a_pixel() {
		const VesaDirectMode modes[] = {
			directMode(320, 240, 24, 8, 16, 8, 8, 8, 0),
			directMode(640, 480, 32, 8, 0, 8, 8, 8, 16),
			directMode(800, 600, 32, 8, 16, 8, 8, 8, 0)
		};
		VesaDirectMode best;
		// ARGB8888 is the 800x600 mode's own format: no conversion, though the mode is bigger
		TS_ASSERT(dosPickDirectMode(modes, ARRAYSIZE(modes), 320, 240, Graphics::PixelFormat(4, 8, 8, 8, 8, 16, 8, 0, 24), 1600, 1200, best));
		TS_ASSERT_EQUALS(best.width, 800);
		// RGBA8888 is no mode's: the smallest 32-bit one
		TS_ASSERT(dosPickDirectMode(modes, ARRAYSIZE(modes), 320, 240, Graphics::PixelFormat(4, 8, 8, 8, 8, 24, 16, 8, 0), 1600, 1200, best));
		TS_ASSERT_EQUALS(best.width, 640);
		// A 24-bit game: the 24-bit mode
		TS_ASSERT(dosPickDirectMode(modes, ARRAYSIZE(modes), 320, 240, Graphics::PixelFormat(3, 8, 8, 8, 0, 16, 8, 0, 0), 1600, 1200, best));
		TS_ASSERT_EQUALS(best.bpp, 24);
		// The largest the menus may use is the limit
		TS_ASSERT(dosPickDirectMode(modes, ARRAYSIZE(modes), 320, 240, Graphics::PixelFormat(4, 8, 8, 8, 8, 16, 8, 0, 24), 640, 480, best));
		TS_ASSERT_EQUALS(best.width, 640);
	}

	void test_a_high_color_game_never_gets_a_true_color_mode() {
		const VesaDirectMode trueColorOnly[] = { directMode(320, 240, 32, 8, 16, 8, 8, 8, 0) };
		const Graphics::PixelFormat gameRGB565(2, 5, 6, 5, 0, 11, 5, 0, 0);
		VesaDirectMode best;
		TS_ASSERT(!dosPickDirectMode(trueColorOnly, 1, 320, 200, gameRGB565, 1600, 1200, best));

		// A high color game in a high color mode of another layout, as before
		const VesaDirectMode rgb555[] = { directMode(640, 480, 15, 5, 10, 5, 5, 5, 0), directMode(320, 240, 32, 8, 16, 8, 8, 8, 0) };
		TS_ASSERT(dosPickDirectMode(rgb555, ARRAYSIZE(rgb555), 320, 200, gameRGB565, 1600, 1200, best));
		TS_ASSERT_EQUALS(best.bpp, 15);
	}

	void test_a_true_color_game_falls_back_to_high_color() {
		// A card with 800x600 in high color only: an 800x600 true color game is converted to it
		const VesaDirectMode modes[] = {
			directMode(640, 480, 32, 8, 16, 8, 8, 8, 0),
			directMode(800, 600, 15, 5, 10, 5, 5, 5, 0),
			directMode(800, 600, 16, 5, 11, 6, 5, 5, 0)
		};
		const Graphics::PixelFormat gameRGBA8888(4, 8, 8, 8, 8, 24, 16, 8, 0);
		VesaDirectMode best;
		TS_ASSERT_EQUALS(dosPickDirectModeAndScale(modes, ARRAYSIZE(modes), 800, 600, gameRGBA8888, 1600, 1200, best), 1);
		TS_ASSERT_EQUALS(best.width, 800);
		TS_ASSERT_EQUALS(best.bpp, 16);                     // 565 ahead of the 555 mode listed first
		// A true color mode that holds it still comes first
		TS_ASSERT_EQUALS(dosPickDirectModeAndScale(modes, ARRAYSIZE(modes), 640, 480, gameRGBA8888, 1600, 1200, best), 1);
		TS_ASSERT_EQUALS(best.bpp, 32);
	}

	void test_a_game_is_doubled_when_no_mode_is_near_its_size() {
		// Eric's P200: nothing in direct color below 640x480
		const VesaDirectMode noLowModes[] = {
			directMode(640, 400, 32, 8, 16, 8, 8, 8, 0),
			directMode(640, 480, 32, 8, 16, 8, 8, 8, 0),
			directMode(800, 600, 32, 8, 16, 8, 8, 8, 0)
		};
		const Graphics::PixelFormat gameRGBA8888(4, 8, 8, 8, 8, 24, 16, 8, 0);
		VesaDirectMode best;
		// 640x400 holds 320x240 only at 1x: 640x480 holds it doubled
		TS_ASSERT_EQUALS(dosPickDirectModeAndScale(noLowModes, ARRAYSIZE(noLowModes), 320, 240, gameRGBA8888, 1600, 1200, best), 2);
		TS_ASSERT_EQUALS(best.width, 640);
		TS_ASSERT_EQUALS(best.height, 480);
		// 320x200 doubled fits 640x400
		TS_ASSERT_EQUALS(dosPickDirectModeAndScale(noLowModes, ARRAYSIZE(noLowModes), 320, 200, gameRGBA8888, 1600, 1200, best), 2);
		TS_ASSERT_EQUALS(best.height, 400);
		// A game the size of a mode stays at 1x
		TS_ASSERT_EQUALS(dosPickDirectModeAndScale(noLowModes, ARRAYSIZE(noLowModes), 640, 480, gameRGBA8888, 1600, 1200, best), 1);
		TS_ASSERT_EQUALS(best.width, 640);
		// Nothing holds it
		TS_ASSERT_EQUALS(dosPickDirectModeAndScale(noLowModes, ARRAYSIZE(noLowModes), 1024, 768, gameRGBA8888, 1600, 1200, best), 0);
	}

	void test_a_game_stays_at_1x_in_a_mode_near_its_size() {
		const VesaDirectMode modes[] = {
			directMode(400, 300, 32, 8, 16, 8, 8, 8, 0),
			directMode(640, 480, 32, 8, 16, 8, 8, 8, 0)
		};
		const Graphics::PixelFormat gameRGBA8888(4, 8, 8, 8, 8, 24, 16, 8, 0);
		VesaDirectMode best;
		TS_ASSERT_EQUALS(dosPickDirectModeAndScale(modes, ARRAYSIZE(modes), 320, 240, gameRGBA8888, 1600, 1200, best), 1);
		TS_ASSERT_EQUALS(best.width, 400);

		// Twice as wide, but no mode holds the game doubled: 1x
		const VesaDirectMode wideOnly[] = { directMode(640, 400, 32, 8, 16, 8, 8, 8, 0) };
		TS_ASSERT_EQUALS(dosPickDirectModeAndScale(wideOnly, 1, 320, 240, gameRGBA8888, 1600, 1200, best), 1);
		TS_ASSERT_EQUALS(best.height, 400);
		// The menus' limit applies to the doubled mode too
		TS_ASSERT_EQUALS(dosPickDirectModeAndScale(modes, ARRAYSIZE(modes), 320, 240, gameRGBA8888, 400, 300, best), 1);
	}

	void test_real_mode_far_pointers() {
		TS_ASSERT_EQUALS(dosVesaRealPointer(0xC0000100), 0xC0100u);   // C000:0100
		TS_ASSERT_EQUALS(dosVesaRealPointer(0x12345678), 0x179B8u);   // 1234:5678
		TS_ASSERT_EQUALS(dosVesaRealPointer(0), 0u);
		TS_ASSERT_EQUALS(dosVesaRealPointer(0xFFFFFFFF), 0x10FFEFu);  // FFFF:FFFF, past 1 MB
	}

	void test_video_memory_in_64_kb_blocks() {
		WRITE_LE_UINT16(_block + 18, 16);                  // a 1 MB card
		TS_ASSERT_EQUALS(dosVesaMemoryKB(_block), 1024);
		WRITE_LE_UINT16(_block + 18, 0x40);                // 4 MB
		TS_ASSERT_EQUALS(dosVesaMemoryKB(_block), 4096);
		WRITE_LE_UINT16(_block + 18, 0);
		TS_ASSERT_EQUALS(dosVesaMemoryKB(_block), 0);
	}

	void test_display_pages() {
		TS_ASSERT_EQUALS(dosVesaPages(1024, 640, 480, 3), 3);    // 300 KB a page: 3 in 1 MB
		TS_ASSERT_EQUALS(dosVesaPages(1024, 640, 480, 2), 2);    // no more than asked for
		TS_ASSERT_EQUALS(dosVesaPages(512, 640, 480, 3), 1);     // only one fits in 512 KB
		TS_ASSERT_EQUALS(dosVesaPages(1024, 1600, 600, 3), 1);   // 800x600 high color: 937 KB a page
		TS_ASSERT_EQUALS(dosVesaPages(2048, 1600, 600, 3), 2);
		TS_ASSERT_EQUALS(dosVesaPages(4096, 320, 200, 3), 3);
	}

	void test_display_pages_without_enough_to_go_on() {
		TS_ASSERT_EQUALS(dosVesaPages(4096, 640, 480, 1), 1);    // flipping not wanted
		TS_ASSERT_EQUALS(dosVesaPages(4096, 640, 480, 0), 1);
		TS_ASSERT_EQUALS(dosVesaPages(0, 640, 480, 3), 1);       // the card does not say
		TS_ASSERT_EQUALS(dosVesaPages(-1, 640, 480, 3), 1);
		TS_ASSERT_EQUALS(dosVesaPages(4096, 0, 480, 3), 1);      // no division by zero
		TS_ASSERT_EQUALS(dosVesaPages(4096, 640, 0, 3), 1);
	}

	void test_a_run_inside_one_bank() {
		uint bank, inWindow;
		TS_ASSERT_EQUALS(dosVesaBankSpan(1000, 640, 65536, 65536, bank, inWindow), 640u);
		TS_ASSERT_EQUALS(bank, 0u);
		TS_ASSERT_EQUALS(inWindow, 1000u);

		TS_ASSERT_EQUALS(dosVesaBankSpan(65536 * 3 + 5, 100, 65536, 65536, bank, inWindow), 100u);
		TS_ASSERT_EQUALS(bank, 3u);
		TS_ASSERT_EQUALS(inWindow, 5u);
	}

	void test_a_run_across_two_banks() {
		// Row 102 of 640x480: starts at 65280, 256 bytes before the end of bank 0
		uint bank, inWindow;
		unsigned long offset = 102ul * 640;
		uint left = 640;
		TS_ASSERT_EQUALS(dosVesaBankSpan(offset, left, 65536, 65536, bank, inWindow), 256u);
		TS_ASSERT_EQUALS(bank, 0u);
		TS_ASSERT_EQUALS(inWindow, 65280u);
		offset += 256;
		left -= 256;
		TS_ASSERT_EQUALS(dosVesaBankSpan(offset, left, 65536, 65536, bank, inWindow), 384u);
		TS_ASSERT_EQUALS(bank, 1u);
		TS_ASSERT_EQUALS(inWindow, 0u);
	}

	void test_a_fine_granularity_moves_the_window_to_the_run() {
		// Cirrus Logic and others: 4 KB granularity, a 64 KB window. The bank starts at the 4 KB step
		// below the run, so most runs fit without a switch
		uint bank, inWindow;
		TS_ASSERT_EQUALS(dosVesaBankSpan(65280, 640, 4096, 65536, bank, inWindow), 640u);
		TS_ASSERT_EQUALS(bank, 15u);
		TS_ASSERT_EQUALS(inWindow, 65280u - 15 * 4096);
	}

	void test_every_byte_of_a_screen_is_copied_once_in_banks() {
		// Copy a 800x600 screen with a pitch of 832 through 64 KB banks and count what lands where
		const uint pitch = 832, height = 600, width = 800;
		unsigned long copied = 0;
		uint switches = 0, lastBank = 0xFFFFFFFF;
		for (uint row = 0; row < height; row++) {
			unsigned long offset = (unsigned long)row * pitch;
			uint left = width;
			while (left > 0) {
				uint bank, inWindow;
				const uint n = dosVesaBankSpan(offset, left, 65536, 65536, bank, inWindow);
				TS_ASSERT_LESS_THAN(0u, n);
				TS_ASSERT_LESS_THAN_EQUALS(inWindow + n, 65536u);
				TS_ASSERT_EQUALS((unsigned long)bank * 65536 + inWindow, offset);
				if (bank != lastBank) {
					switches++;
					lastBank = bank;
				}
				copied += n;
				offset += n;
				left -= n;
			}
		}
		TS_ASSERT_EQUALS(copied, (unsigned long)width * height);
		TS_ASSERT_EQUALS(switches, (pitch * (height - 1) + width - 1) / 65536 + 1);
	}

private:
	byte _block[256];

	static VesaModeInfo mode256() {
		VesaModeInfo mi;
		memset(&mi, 0, sizeof(mi));
		mi.attributes = kDosVesaModeSupported | kDosVesaModeGraphics | kDosVesaModeLinear;
		mi.bitsPerPixel = 8;
		mi.memoryModel = kDosVesaPackedPixel;
		mi.xResolution = 640;
		mi.yResolution = 480;
		mi.physBase = 0xE0000000;
		return mi;
	}

	static VesaDirectMode directMode(uint16 width, uint16 height, byte bpp, byte redSize, byte redPos,
	                                 byte greenSize, byte greenPos, byte blueSize, byte bluePos) {
		VesaDirectMode mode;
		memset(&mode, 0, sizeof(mode));
		mode.width = width;
		mode.height = height;
		mode.bpp = bpp;
		mode.pitch = width * dosVesaBytesPerPixel(bpp);
		mode.redSize = redSize;
		mode.redPos = redPos;
		mode.greenSize = greenSize;
		mode.greenPos = greenPos;
		mode.blueSize = blueSize;
		mode.bluePos = bluePos;
		mode.linear = true;
		return mode;
	}

	void setFields(byte rs, byte rp, byte gs, byte gp, byte bs, byte bp) {
		_block[0x1F] = rs;
		_block[0x20] = rp;
		_block[0x21] = gs;
		_block[0x22] = gp;
		_block[0x23] = bs;
		_block[0x24] = bp;
	}
};
