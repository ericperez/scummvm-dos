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

#define FORBIDDEN_SYMBOL_ALLOW_ALL
#include "common/scummsys.h"

#if defined(USE_DOS_DRIVER)

#include <stdlib.h>

#include "backends/platform/dos/dos-testing.h"

// DJGPP's mallinfo(), declared only in libc/malldbg.h: the same layout, under a name of its own
extern "C" {
	struct DosMallinfo {
		int arena;
		int ordblks;
		int smblks;
		int hblks;
		int hblkhd;
		int usmblks;
		int fsmblks;
		int uordblks; ///< heap space in use
		int fordblks;
		int keepcost;
	};
	struct DosMallinfo mallinfo(void);
}

namespace {

DOSTestingAids g_testingAids;
bool g_testingAidsRead = false;

} // End of anonymous namespace

const DOSTestingAids &dosTestingAids() {
	if (!g_testingAidsRead) {
		g_testingAidsRead = true;
		g_testingAids.banked = getenv("SCUMMVM_DOS_BANKED");
		g_testingAids.cdTest = getenv("SCUMMVM_DOS_CDTEST");
		g_testingAids.clicks = getenv("SCUMMVM_DOS_CLICKS");
		g_testingAids.driveTest = getenv("SCUMMVM_DOS_DRIVETEST");
		g_testingAids.edidSize = getenv("SCUMMVM_DOS_EDID_SIZE");
		g_testingAids.features = getenv("SCUMMVM_DOS_FEATURES");
		g_testingAids.joyTest = getenv("SCUMMVM_DOS_JOYTEST");
		g_testingAids.kbdTest = getenv("SCUMMVM_DOS_KBDTEST");
		g_testingAids.mode = getenv("SCUMMVM_DOS_MODE");
		g_testingAids.modeMax = getenv("SCUMMVM_DOS_MODE_MAX");
		g_testingAids.palTest = getenv("SCUMMVM_DOS_PALTEST");
		g_testingAids.pluginTest = getenv("SCUMMVM_DOS_PLUGINTEST");
		g_testingAids.plugLog = getenv("SCUMMVM_DOS_PLUGLOG");
		g_testingAids.quitAt = getenv("SCUMMVM_DOS_QUITAT");
		g_testingAids.rtl = getenv("SCUMMVM_DOS_RTL");
		g_testingAids.shots = getenv("SCUMMVM_DOS_SHOTS");
		g_testingAids.testExit = getenv("SCUMMVM_DOS_TESTEXIT");
		g_testingAids.verify = getenv("SCUMMVM_DOS_VERIFY");
	}
	return g_testingAids;
}

unsigned dosHeapInUse() {
	struct DosMallinfo info = mallinfo();
	return (unsigned)info.uordblks;
}

#endif
