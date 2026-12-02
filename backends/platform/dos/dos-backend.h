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

#ifndef BACKENDS_PLATFORM_DOS_BACKEND_H
#define BACKENDS_PLATFORM_DOS_BACKEND_H

/**
 * Log what the backend found at start-up (such as the sound card, or no TCP/IP stack for the local web server).
 * Called by the graphics manager once the screen is in a graphics mode, so that it goes to the log file rather
 * than the text screen.
 */
void dosLogStartup();

/**
 * Give the sound output a turn: the MIDI driver calls this while it waits on the MPU-401 (the dos backend mixes
 * then; SDL's DOS threads are cooperative and the sound card is fed from one of them).
 */
void dosPumpAudio();

/**
 * Run the dos backend's own work for one poll of the events: its timers, the sound output and its testing aids.
 * Called by DOSEventSource before it reads the mouse, keyboard and joystick.
 */
void dosUpdate();

/** Silence the FM chip (dos-opl.cpp), as the program leaves. */
void dosOplSilence();

#endif
