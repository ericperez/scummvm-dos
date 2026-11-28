#include <cxxtest/TestSuite.h>

#include "backends/platform/dos/dos-joystick.h"

/**
 * The joystick of the DOS port, the arithmetic part: the buttons in a game port reading and the joystick
 * buttons they are, whether the readings of a resting stick are those of a stick, and the axis positions
 * the joystick events give. See dos-joystick.h.
 */
class DosJoystickTestSuite : public CxxTest::TestSuite {
public:
	void test_buttons_are_the_high_nibble_and_active_low() {
		TS_ASSERT_EQUALS(dosJoyButtons(0xFF), 0);                // nothing pressed: all bits high
		TS_ASSERT_EQUALS(dosJoyButtons(0xEF), 1);                // bit 4 low: button 1
		TS_ASSERT_EQUALS(dosJoyButtons(0xDF), 2);                // bit 5 low: button 2
		TS_ASSERT_EQUALS(dosJoyButtons(0xCF), 3);                // both
		TS_ASSERT_EQUALS(dosJoyButtons(0xBF), 4);                // bit 6 low: button 3
		TS_ASSERT_EQUALS(dosJoyButtons(0x7F), 8);                // bit 7 low: button 4
	}

	void test_the_axis_bits_are_ignored() {
		TS_ASSERT_EQUALS(dosJoyButtons(0xF0), 0);                // axes running
		TS_ASSERT_EQUALS(dosJoyButtons(0xFC), 0);
		TS_ASSERT_EQUALS(dosJoyButtons(0x00), 15);               // everything low: all four pressed
		TS_ASSERT_EQUALS(dosJoyButtons(0xEF | 0x0F), 1);
	}

	void test_buttons_are_the_joystick_buttons_sdl_gives_them() {
		TS_ASSERT_EQUALS(dosJoyButtonId(0), (int)Common::JOYSTICK_BUTTON_A);    // left click in the default keymap
		TS_ASSERT_EQUALS(dosJoyButtonId(1), (int)Common::JOYSTICK_BUTTON_B);    // right click
		TS_ASSERT_EQUALS(dosJoyButtonId(2), (int)Common::JOYSTICK_BUTTON_X);
		TS_ASSERT_EQUALS(dosJoyButtonId(3), (int)Common::JOYSTICK_BUTTON_Y);
	}

	void test_a_steady_centred_stick_is_calibrated() {
		int cx = 0, cy = 0;
		TS_ASSERT(dosJoyCalibrated(600, 780, 98, 102, 128, 132, 6, cx, cy));
		TS_ASSERT_EQUALS(cx, 100);
		TS_ASSERT_EQUALS(cy, 130);
	}

	void test_readings_that_scatter_are_not_a_stick() {
		int cx = 0, cy = 0;
		// Centre 100, but the readings range over 60..140: nothing is attached
		TS_ASSERT(!dosJoyCalibrated(600, 600, 60, 140, 98, 102, 6, cx, cy));
		TS_ASSERT(!dosJoyCalibrated(600, 600, 98, 102, 60, 140, 6, cx, cy));
	}

	void test_the_spread_may_be_a_quarter_of_the_centre() {
		int cx = 0, cy = 0;
		TS_ASSERT(dosJoyCalibrated(600, 600, 90, 110, 90, 110, 6, cx, cy));      // 20 * 4 = 80 <= 100
		TS_ASSERT(dosJoyCalibrated(600, 600, 88, 113, 90, 110, 6, cx, cy));      // 25 * 4 = 100: still fine
		TS_ASSERT(!dosJoyCalibrated(600, 600, 87, 113, 90, 110, 6, cx, cy));     // 26 * 4 = 104: too much
	}

	void test_a_centre_too_small_to_measure_is_refused() {
		int cx = 0, cy = 0;
		TS_ASSERT(!dosJoyCalibrated(60, 600, 10, 10, 100, 100, 6, cx, cy));      // x centre 10
		TS_ASSERT(!dosJoyCalibrated(600, 60, 100, 100, 10, 10, 6, cx, cy));      // y centre 10
		TS_ASSERT(dosJoyCalibrated(90, 90, 15, 15, 15, 15, 6, cx, cy));          // 15 is the least
		TS_ASSERT(!dosJoyCalibrated(84, 84, 14, 14, 14, 14, 6, cx, cy));
	}

	void test_no_readings_is_not_a_stick() {
		int cx = 0, cy = 0;
		TS_ASSERT(!dosJoyCalibrated(0, 0, 0, 0, 0, 0, 0, cx, cy));
	}

	void test_a_stick_at_rest_is_at_the_centre() {
		TS_ASSERT_EQUALS(dosJoyAxisPosition(100, 100), 0);
		TS_ASSERT_EQUALS(dosJoyAxisPosition(100, 0), 0);         // no calibration: nothing
	}

	void test_the_dead_zone_is_a_fifth_of_the_travel() {
		TS_ASSERT_EQUALS(dosJoyAxisPosition(119, 100), 0);       // 190 thousandths
		TS_ASSERT_EQUALS(dosJoyAxisPosition(80, 100), 0);        // 200: still in it
		TS_ASSERT(dosJoyAxisPosition(125, 100) > 0);             // 250: out of it
		TS_ASSERT(dosJoyAxisPosition(75, 100) < 0);
	}

	void test_full_deflection_is_the_full_axis() {
		TS_ASSERT_EQUALS(dosJoyAxisPosition(200, 100), Common::JOYAXIS_MAX);
		TS_ASSERT_EQUALS(dosJoyAxisPosition(0, 100), -Common::JOYAXIS_MAX);
		TS_ASSERT_EQUALS(dosJoyAxisPosition(500, 100), Common::JOYAXIS_MAX);    // beyond it: the same
		TS_ASSERT_EQUALS(dosJoyAxisPosition(-300, 100), -Common::JOYAXIS_MAX);
	}

	void test_the_axis_is_linear_beyond_the_dead_zone() {
		// 600 thousandths: halfway between the dead zone and full deflection
		TS_ASSERT_EQUALS(dosJoyAxisPosition(160, 100), Common::JOYAXIS_MAX / 2);
		TS_ASSERT_EQUALS(dosJoyAxisPosition(40, 100), -(Common::JOYAXIS_MAX / 2));
		int16 last = 0;
		for (int raw = 120; raw <= 200; raw += 5) {
			const int16 position = dosJoyAxisPosition(raw, 100);
			TS_ASSERT(position >= last);
			last = position;
		}
	}
};
