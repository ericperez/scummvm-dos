#include <cxxtest/TestSuite.h>

#include "common/str.h"

#include "backends/platform/dos/dos-memory.h"

/**
 * The message a DOS machine with too little memory gets: what was asked for, next to what the system has.
 * See dos-memory.h.
 */
class DosMemoryTestSuite : public CxxTest::TestSuite {
public:
	void test_message_compares_request_and_system() {
		char message[256];
		dosMemoryMessage(message, sizeof(message), 3072 * 1024, 20000 * 1024, 22936 * 1024);
		TS_ASSERT_EQUALS(Common::String(message),
		                 "ScummVM ran out of memory.\n"
		                 "It tried to allocate 3072 KB more, with 20000 KB already in use.\n"
		                 "This system has 22936 KB of RAM for programs, besides any swap file.\n"
		                 "64 MB of RAM or more is recommended.\n");
	}

	void test_small_requests_are_rounded_up() {
		char message[256];
		dosMemoryMessage(message, sizeof(message), 1, 0, 1024);
		TS_ASSERT(Common::String(message).contains("allocate 1 KB more"));
		dosMemoryMessage(message, sizeof(message), 1025, 0, 1024);
		TS_ASSERT(Common::String(message).contains("allocate 2 KB more"));
	}

	void test_unknown_system_memory_is_left_out() {
		char message[256];
		dosMemoryMessage(message, sizeof(message), 1024, 1024, 0);
		TS_ASSERT(!Common::String(message).contains("This system"));
		TS_ASSERT(Common::String(message).contains("recommended"));
	}

	void test_largest_values_fit() {
		char message[256];
		dosMemoryMessage(message, sizeof(message), 0xFFFFFC00U, 0xFFFFFFFFU, 0xFFFFFFFFU);
		const Common::String text(message);
		TS_ASSERT(text.contains("allocate 4194303 KB more, with 4194303 KB"));
		TS_ASSERT(text.hasSuffix("recommended.\n"));
	}

	void test_lines_fit_the_text_screen() {
		char message[256];
		dosMemoryMessage(message, sizeof(message), 0xFFFFFC00U, 0xFFFFFFFFU, 0xFFFFFFFFU);
		uint column = 0;
		for (const char *text = message; *text; text++) {
			column = *text == '\n' ? 0 : column + 1;
			TS_ASSERT_LESS_THAN(column, 80U);
		}
	}

	void test_absurd_sizes_are_not_a_shortage() {
		TS_ASSERT(dosIsMemoryShortage(1));
		TS_ASSERT(dosIsMemoryShortage(512 * 1024 * 1024));
		TS_ASSERT(!dosIsMemoryShortage(0));
		TS_ASSERT(!dosIsMemoryShortage(0x80000000U));
		TS_ASSERT(!dosIsMemoryShortage(0xFFFFFFFFU));
	}
};
