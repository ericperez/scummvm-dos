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

// Game port joystick arithmetic for dos-input.cpp; no port access, so unit tested on the host.
// Each axis is a timer counted in port reads; a centerd stick gives about half the maximum.

#ifndef BACKENDS_EVENTS_DOS_JOYSTICK_H
#define BACKENDS_EVENTS_DOS_JOYSTICK_H

#include "common/events.h"

enum {
	kDosJoyButtons = 4,     ///< buttons on the game port: two of each of its two sticks
	kDosJoyDeadZone = 200   ///< thousandths of the travel around the center read as the center (port noise)
};

/**
 * The buttons pressed in a game port reading: bits 4 to 7 of the port, clear while pressed.
 *
 * @param portValue  a byte read from port 201h
 * @return a bit for each button pressed, button 1 in bit 0
 */
static inline int dosJoyButtons(unsigned portValue) {
	return (~portValue >> 4) & 15;
}

/**
 * The button ScummVM's joystick events give a game port button, as SDL gives a joystick's first four.
 *
 * @param button  0 to 3, from the bits of dosJoyButtons()
 * @return the Common::JoystickButton
 */
static inline int dosJoyButtonId(int button) {
	static const int buttonIds[kDosJoyButtons] = {
		Common::JOYSTICK_BUTTON_A, Common::JOYSTICK_BUTTON_B, Common::JOYSTICK_BUTTON_X, Common::JOYSTICK_BUTTON_Y
	};
	return buttonIds[button];
}

/** Are resting readings steady enough to be a stick? An empty port gives noise. */
static inline bool dosJoyCalibrated(int sumX, int sumY, int minX, int maxX, int minY, int maxY, int samples,
                                    int &centerX, int &centerY) {
	if (samples < 1)
		return false;
	centerX = sumX / samples;
	centerY = sumY / samples;
	if (centerX < 15 || centerY < 15)
		return false;
	if ((maxX - minX) * 4 > centerX || (maxY - minY) * 4 > centerY)
		return false;
	return true;
}

/**
 * Where an axis is, for an EVENT_JOYAXIS_MOTION: from -JOYAXIS_MAX to JOYAXIS_MAX, 0 at the center and
 * within the dead zone around it (kDosJoyDeadZone), which keeps the noise of the port's timers out.
 * The keymapper's virtual mouse applies the user's own dead zone (joystick_deadzone) on top.
 *
 * @param raw     the axis timer, in port reads
 * @param center  the timer with the stick centerd (dosJoyCalibrated())
 * @return the position
 */
static inline int16 dosJoyAxisPosition(int raw, int center) {
	if (center <= 0)
		return 0;

	// How far the stick is from the center, in thousandths of its travel
	int deflection = (raw - center) * 1000 / center;
	if (deflection < -1000)
		deflection = -1000;
	if (deflection > 1000)
		deflection = 1000;

	const int magnitude = deflection < 0 ? -deflection : deflection;
	if (magnitude <= kDosJoyDeadZone)
		return 0;
	const int position = (magnitude - kDosJoyDeadZone) * Common::JOYAXIS_MAX / (1000 - kDosJoyDeadZone);
	return (int16)(deflection < 0 ? -position : position);
}

#endif
