#include <cxxtest/TestSuite.h>

#include "backends/platform/dos/dos-banner.h"

/**
 * The banner shown while a game starts on the DOS port: its size on screens of different resolutions, and how its
 * text is broken into lines. See dos-banner.h.
 */
class DosBannerTestSuite : public CxxTest::TestSuite {
public:
	void test_layout_vga() {
		// VGA mode 13h: the 8x8 font 1:1
		const DosBannerLayout l = dosBannerLayout(320, 200);
		TS_ASSERT_EQUALS(l.scale, 1);
		TS_ASSERT_EQUALS(l.margin, 4);
		TS_ASSERT_EQUALS(l.glyph, 8);
		TS_ASSERT_EQUALS(l.lineStep, 9);
		TS_ASSERT_EQUALS(l.perLine, 39);
		TS_ASSERT_EQUALS(l.maxLines, 21);
	}

	void test_layout_scales_with_screen() {
		// The same share of the screen at a higher resolution
		TS_ASSERT_EQUALS(dosBannerLayout(640, 400).scale, 2);
		TS_ASSERT_EQUALS(dosBannerLayout(640, 400).perLine, 39);
		TS_ASSERT_EQUALS(dosBannerLayout(640, 480).scale, 2);
		TS_ASSERT_EQUALS(dosBannerLayout(800, 600).scale, 2);
		TS_ASSERT_EQUALS(dosBannerLayout(1024, 768).scale, 3);
		TS_ASSERT_EQUALS(dosBannerLayout(1280, 1024).scale, 4);
	}

	void test_layout_small_screen() {
		const DosBannerLayout l = dosBannerLayout(100, 60);
		TS_ASSERT_EQUALS(l.scale, 1);
		TS_ASSERT_EQUALS(l.perLine, 11);
		TS_ASSERT(l.maxLines >= 1);
	}

	void test_layout_fits_screen() {
		static const int sizes[][2] = { { 320, 200 }, { 320, 240 }, { 640, 400 }, { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1280, 1024 }, { 1600, 1200 } };
		for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
			const DosBannerLayout l = dosBannerLayout(sizes[i][0], sizes[i][1]);
			TS_ASSERT(l.margin + l.perLine * l.glyph <= sizes[i][0]);
			TS_ASSERT(l.margin + l.maxLines * l.lineStep <= sizes[i][1]);
		}
	}

	void test_wrap_short() {
		Common::String out;
		TS_ASSERT_EQUALS(dosBannerWrap("Hello\n", 20, 3, out), 1);
		TS_ASSERT_EQUALS(out, "Hello\n");
	}

	void test_wrap_at_spaces() {
		Common::String out;
		TS_ASSERT_EQUALS(dosBannerWrap("one two three four", 9, 5, out), 3);
		TS_ASSERT_EQUALS(out, "one two\nthree\nfour\n");
		TS_ASSERT_EQUALS(dosBannerWrap("one two three four", 10, 5, out), 2);
		TS_ASSERT_EQUALS(out, "one two\nthree four\n");
	}

	void test_wrap_exact_width() {
		Common::String out;
		TS_ASSERT_EQUALS(dosBannerWrap("abcd efgh", 4, 5, out), 2);
		TS_ASSERT_EQUALS(out, "abcd\nefgh\n");
	}

	void test_wrap_long_word() {
		Common::String out;
		TS_ASSERT_EQUALS(dosBannerWrap("abcdefghij", 4, 5, out), 3);
		TS_ASSERT_EQUALS(out, "abcd\nefgh\nij\n");
	}

	void test_wrap_newlines() {
		Common::String out;
		TS_ASSERT_EQUALS(dosBannerWrap("ab\n\ncd\n", 10, 5, out), 2);
		TS_ASSERT_EQUALS(out, "ab\ncd\n");
	}

	void test_wrap_max_lines() {
		Common::String out;
		TS_ASSERT_EQUALS(dosBannerWrap("aa bb cc dd", 2, 2, out), 2);
		TS_ASSERT_EQUALS(out, "aa\nbb\n");
	}

	void test_wrap_launch_message() {
		// The message the launcher logs as a game starts, on the 320x200 screen: all of it, broken between words
		const char *msg = "User picked target 'testbed' (engine ID 'testbed', game ID 'testbed')...\n";
		const DosBannerLayout l = dosBannerLayout(320, 200);
		Common::String out;
		const int lines = dosBannerWrap(msg, l.perLine, l.maxLines, out);
		TS_ASSERT_EQUALS(out, "User picked target 'testbed' (engine ID\n'testbed', game ID 'testbed')...\n");
		TS_ASSERT_EQUALS(lines, 2);
	}

	void test_wrap_has_no_limit_but_the_lines() {
		// The lines are not cut short by a buffer: every line that fits the screen is there
		Common::String out;
		TS_ASSERT_EQUALS(dosBannerWrap("abc def ghi", 3, 5, out), 3);
		TS_ASSERT_EQUALS(out, "abc\ndef\nghi\n");
		Common::String longWord;
		for (int letter = 0; letter < 400; letter++)
			longWord += (char)('a' + letter % 26);
		TS_ASSERT_EQUALS(dosBannerWrap(longWord.c_str(), 10, 50, out), 40);
		TS_ASSERT_EQUALS(out.size(), 440u);
	}
};
