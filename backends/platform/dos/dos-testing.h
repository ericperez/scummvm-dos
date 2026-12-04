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

#ifndef BACKENDS_PLATFORM_DOS_TESTING_H
#define BACKENDS_PLATFORM_DOS_TESTING_H

/**
 * The testing aids of the DOS backends: SCUMMVM_DOS_* environment variables
 * that the DOSBox-X tests set (see tests/README.md). Each is the variable's
 * value, or null when it is not set.
 */
struct DOSTestingAids {
	const char *banked;     ///< SCUMMVM_DOS_BANKED
	const char *cdTest;     ///< SCUMMVM_DOS_CDTEST
	const char *clicks;     ///< SCUMMVM_DOS_CLICKS
	const char *driveTest;  ///< SCUMMVM_DOS_DRIVETEST
	const char *edidSize;   ///< SCUMMVM_DOS_EDID_SIZE
	const char *features;   ///< SCUMMVM_DOS_FEATURES
	const char *joyTest;    ///< SCUMMVM_DOS_JOYTEST
	const char *kbdTest;    ///< SCUMMVM_DOS_KBDTEST
	const char *mode;       ///< SCUMMVM_DOS_MODE
	const char *modeMax;    ///< SCUMMVM_DOS_MODE_MAX
	const char *palTest;    ///< SCUMMVM_DOS_PALTEST
	const char *pluginTest; ///< SCUMMVM_DOS_PLUGINTEST
	const char *plugLog;    ///< SCUMMVM_DOS_PLUGLOG
	const char *quitAt;     ///< SCUMMVM_DOS_QUITAT
	const char *rtl;        ///< SCUMMVM_DOS_RTL
	const char *shots;      ///< SCUMMVM_DOS_SHOTS
	const char *testExit;   ///< SCUMMVM_DOS_TESTEXIT
	const char *verify;     ///< SCUMMVM_DOS_VERIFY
};

/**
 * @return the testing aids, read from the environment at the first call
 */
const DOSTestingAids &dosTestingAids();

/**
 * @return the heap in use, in bytes
 */
unsigned dosHeapInUse();

#endif
