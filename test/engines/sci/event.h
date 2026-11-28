#include <cxxtest/TestSuite.h>

#include "engines/sci/event.h"

/**
 * Test suite for the events that skip a line of speech the interpreter waits
 * for itself (Sci::isSkipSpeechEvent), such as the hi-res portraits of the
 * Windows release of KQ6.
 */
class SciSkipSpeechEventTestSuite : public CxxTest::TestSuite {
public:
	static Sci::SciEvent makeEvent(Sci::SciEventType type, uint16 character) {
		Sci::SciEvent event;
		event.type = type;
		event.modifiers = Sci::kSciKeyModNone;
		event.character = character;
		return event;
	}

	void test_mouse_click_skips() {
		TS_ASSERT(Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventMousePress, 0)));
	}

	void test_escape_skips() {
		TS_ASSERT(Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventKeyDown, Sci::kSciKeyEsc)));
	}

	void test_period_skips() {
		// '.' skips a line of speech in the other engines (in SCUMM, for example)
		TS_ASSERT(Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventKeyDown, '.')));
	}

	void test_other_keys_do_not_skip() {
		TS_ASSERT(!Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventKeyDown, Sci::kSciKeyEnter)));
		TS_ASSERT(!Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventKeyDown, ' ')));
		TS_ASSERT(!Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventKeyDown, 'a')));
		TS_ASSERT(!Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventKeyDown, Sci::kSciKeyUp)));
	}

	void test_key_release_of_period_does_not_skip() {
		TS_ASSERT(!Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventKeyUp, '.')));
	}

	void test_key_release_does_not_skip() {
		// SCI1.1 sends the release of a key, and the press of a modifier key alone, as a key-up event
		TS_ASSERT(!Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventKeyUp, 0x8000)));
	}

	void test_mouse_release_does_not_skip() {
		TS_ASSERT(!Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventMouseRelease, 0)));
	}

	void test_no_event_does_not_skip() {
		TS_ASSERT(!Sci::isSkipSpeechEvent(makeEvent(Sci::kSciEventNone, 0)));
	}
};
