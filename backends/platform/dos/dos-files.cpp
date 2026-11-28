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

#include <dpmi.h>
#include <go32.h>

#include "common/config-manager.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/path.h"
#include "common/textconsole.h"

#include "common/savefile.h"
#include "common/stream.h"
#include "common/system.h"

#include "backends/saves/default/default-saves.h"
#include "backends/platform/dos/dos-files.h"
#include "backends/platform/dos/dos-filesys.h"

extern "C" int _use_lfn(const char *path);

namespace {

bool longFileNames() {
	return _use_lfn(".") != 0;
}

} // End of anonymous namespace

Common::String dosScreenshotFileName(const Common::String &target, uint screenshotNumber, const char *extension) {
	return dosScreenshotName(target, screenshotNumber, extension, longFileNames());
}

DefaultSaveFileManager *dosCreateSaveFileManager() {
	return new DOSSaveFileManager(longFileNames);
}

void dosAddDataFolders(Common::SearchSet &set, int priority) {
	// The current folder (normally the program's), and DATA inside it for tidier installs
	static const char *const folders[] = { ".", "DATA" };

	for (uint i = 0; i < ARRAYSIZE(folders); i++) {
		Common::FSNode folder(folders[i]);
		if (!folder.exists() || !folder.isDirectory())
			continue;

		// By their long names (with a long file name driver) and by their 8.3 ones
		set.addDirectory(folders[i], folder, priority, 1, false);
		set.add(Common::String("dos-short-names-") + folders[i], new DOSShortNameArchive(folder), priority - 1, true);
	}
}

namespace {

int g_saveTestFailures = 0;
int g_saveTestChecks = 0;

void saveTestCheck(bool passed, const char *what) {
	g_saveTestChecks++;
	if (!passed) {
		g_saveTestFailures++;
		warning("SAVETEST: FAILED %s", what);
	}
}

bool saveTestWrite(const Common::String &name, const Common::String &text) {
	Common::OutSaveFile *out = g_system->getSavefileManager()->openForSaving(name, false);
	if (!out)
		return false;
	out->writeString(text);
	out->finalize();
	const bool written = !out->err();
	delete out;
	return written;
}

Common::String saveTestRead(const Common::String &name, bool raw) {
	Common::SaveFileManager *saves = g_system->getSavefileManager();
	Common::InSaveFile *in = raw ? saves->openRawFile(name) : saves->openForLoading(name);
	if (!in)
		return Common::String();
	Common::String text = in->readString(0, in->size());
	delete in;
	return text;
}

} // End of anonymous namespace

void dosSaveSelfTest() {
	Common::SaveFileManager *saves = g_system->getSavefileManager();
	warning("SAVETEST: start, %s long file names", longFileNames() ? "with" : "without");

	// The next run: the configuration the first one saved is there
	if (ConfMan.hasKey("dos_savetest_runs", Common::ConfigManager::kApplicationDomain)) {
		const int runs = ConfMan.getInt("dos_savetest_runs", Common::ConfigManager::kApplicationDomain);
		warning("SAVETEST: OK the configuration of the last run was read back (run %d)", runs + 1);
		return;
	}

	// The runtime test leaves MONKEY2-.000 ("OLD", a cut name both targets have) and SAVETEST.S10 ("TEN", save 10)
	saveTestCheck(!saves->exists("monkey2-vga.000"), "monkey2-vga.000 is taken to be MONKEY2-.000");
	saveTestCheck(!saves->exists("monkey2-ega.000"), "monkey2-ega.000 is taken to be MONKEY2-.000");
	saveTestCheck(saves->listSavefiles("monkey2-vga.###").empty(), "monkey2-vga lists another target's save");

	saveTestCheck(saveTestWrite("monkey2-vga.000", "VGA"), "monkey2-vga.000 cannot be written");
	saveTestCheck(saveTestWrite("monkey2-ega.000", "EGA"), "monkey2-ega.000 cannot be written");
	saveTestCheck(saveTestRead("monkey2-vga.000", false) == "VGA", "monkey2-vga.000 does not read back");
	saveTestCheck(saveTestRead("monkey2-ega.000", false) == "EGA", "monkey2-ega.000 does not read back");
	saveTestCheck(saves->listSavefiles("monkey2-vga.###").size() == 1, "monkey2-vga does not list its one save");

	saveTestCheck(!saves->exists("savetest.s100"), "save 100 is taken to be save 10");
	saveTestCheck(saveTestWrite("savetest.s100", "HUNDRED"), "savetest.s100 cannot be written");
	saveTestCheck(saveTestRead("savetest.s100", false) == "HUNDRED", "savetest.s100 does not read back");
	saveTestCheck(saveTestRead("savetest.s10", true) == "TEN", "save 10 was written over");

	saveTestCheck(saves->removeSavefile("monkey2-ega.000"), "monkey2-ega.000 cannot be removed");
	saveTestCheck(!saves->exists("monkey2-ega.000"), "monkey2-ega.000 is still there");
	saveTestCheck(saveTestRead("monkey2-vga.000", false) == "VGA", "monkey2-vga.000 went with it");
	saveTestCheck(saveTestRead("monkey2-.000", true) == "OLD", "MONKEY2-.000 was written over or removed");

	// The configuration: saved now, read back by the next run
	ConfMan.setInt("dos_savetest_runs", 1, Common::ConfigManager::kApplicationDomain);
	ConfMan.flushToDisk();

	if (g_saveTestFailures)
		warning("SAVETEST: FAILED %d of %d checks", g_saveTestFailures, g_saveTestChecks);
	else
		warning("SAVETEST: OK %d checks", g_saveTestChecks);
}

Common::String dosSystemLanguage() {
	// INT 21h, AX=3800h: country information. The country code comes back in BX.
	__dpmi_regs r;
	r.x.ax = 0x3800;
	r.x.ds = __tb >> 4;
	r.x.dx = __tb & 15;
	if (__dpmi_int(0x21, &r) != 0 || (r.x.flags & 1))
		return "en_US";

	return dosLanguageForCountry(r.x.bx);
}

#endif // USE_DOS_DRIVER
