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
#include <sys/movedata.h>

#include "common/config-manager.h"
#include "common/debug.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/path.h"
#include "common/textconsole.h"

#include "common/savefile.h"
#include "common/stream.h"
#include "common/system.h"

#include "backends/saves/default/default-saves.h"
#include "backends/platform/dos/dos-drives.h"
#include "backends/platform/dos/dos-files.h"
#include "backends/platform/dos/dos-filesys.h"

extern "C" int _use_lfn(const char *path);

namespace {

bool longFileNames() {
	return _use_lfn(".") != 0;
}

} // End of anonymous namespace

namespace {

/** INT 21h, AX=44xxh (IOCTL) on a drive (1 = A:); false if DOS refused */
bool driveIoctl(uint8 function, uint drive, __dpmi_regs &regs) {
	memset(&regs, 0, sizeof(regs));
	regs.x.ax = 0x4400 | function;
	regs.h.bl = drive;
	return __dpmi_int(0x21, &regs) == 0 && !(regs.x.flags & 1);
}

DosDriveInfo driveInfo(uint drive) {
	DosDriveInfo info;
	__dpmi_regs regs;

	// None of these read the disk
	if (!driveIoctl(0x09, drive, regs))
		return info;
	info.exists = true;
	info.remote = (regs.x.dx & 0x1000) != 0;
	if (driveIoctl(0x08, drive, regs))
		info.removable = (regs.x.ax == 0);
	if (driveIoctl(0x0E, drive, regs))
		info.activeLetter = regs.h.al;
	return info;
}

/** INT 21h, AH=36h: reads the disk; fails if there is none, with critical errors failed (see dosListDrives()) */
bool driveReady(uint drive) {
	__dpmi_regs regs;
	memset(&regs, 0, sizeof(regs));
	regs.h.ah = 0x36;
	regs.h.dl = drive;
	return __dpmi_int(0x21, &regs) == 0 && regs.x.ax != 0xFFFF;
}

} // End of anonymous namespace

void dosListDrives(Common::StringArray &roots) {
	// While the drives are looked at, DOS's critical error handler (INT 24h) answers "Fail" at once
	// instead of asking the user to abort, retry or fail: an empty drive is simply not listed
	static const uint8 failHandler[] = { 0xB0, 0x03, 0xCF }; // mov al, 3; iret
	int handlerSelector = 0;
	const int handlerSegment = __dpmi_allocate_dos_memory(1, &handlerSelector);
	__dpmi_raddr oldHandler;
	if (handlerSegment != -1) {
		dosmemput(failHandler, sizeof(failHandler), handlerSegment * 16);
		__dpmi_get_real_mode_interrupt_vector(0x24, &oldHandler);
		__dpmi_raddr newHandler;
		newHandler.offset16 = 0;
		newHandler.segment = handlerSegment;
		__dpmi_set_real_mode_interrupt_vector(0x24, &newHandler);
	}

	for (uint drive = 1; drive <= 26; drive++) {
		const DosDriveInfo info = driveInfo(drive);
		const DosDriveListing listing = dosDriveListing(drive, info);
		if (listing == kDosDriveHidden)
			continue;

		if (listing == kDosDriveIfReady) {
			// Without a handler of our own, an empty floppy drive would ask the user for a diskette
			if (handlerSegment == -1)
				continue;
			if (dosDriveNeedsLetter(drive, info)) {
				__dpmi_regs regs;
				driveIoctl(0x0F, drive, regs);
			}
			if (!driveReady(drive))
				continue;
		}
		roots.push_back(dosDriveRoot(drive));
	}

	if (handlerSegment != -1) {
		__dpmi_set_real_mode_interrupt_vector(0x24, &oldHandler);
		__dpmi_free_dos_memory(handlerSelector);
	}
}

void dosDriveSelfTest() {
	const uint32 startMs = g_system->getMillis();
	Common::FSNode top = Common::FSNode(Common::Path("C:/", '/')).getParent();
	Common::FSList drives;
	if (!top.getChildren(drives, Common::FSNode::kListAll, false) || drives.empty()) {
		warning("DRIVETEST: FAILED no drives above C:\\");
		return;
	}

	Common::String names;
	for (const Common::FSNode &drive : drives)
		names += " " + drive.getName();
	const bool topOfTree = (top.getParent().getPath() == top.getPath());
	warning("DRIVETEST: drives%s; top %s; %u ms", names.c_str(), topOfTree ? "yes" : "no", (uint)(g_system->getMillis() - startMs));
}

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

struct DosFeatureName {
	OSystem::Feature feature;
	const char *name;
};

// Every OSystem::Feature, in the order of the enum
const DosFeatureName kDosFeatureNames[] = {
	{ OSystem::kFeatureFullscreenMode, "FullscreenMode" },
	{ OSystem::kFeatureAspectRatioCorrection, "AspectRatioCorrection" },
	{ OSystem::kFeatureFilteringMode, "FilteringMode" },
	{ OSystem::kFeatureStretchMode, "StretchMode" },
	{ OSystem::kFeatureVirtualKeyboard, "VirtualKeyboard" },
	{ OSystem::kFeatureCursorPalette, "CursorPalette" },
	{ OSystem::kFeatureCursorAlpha, "CursorAlpha" },
	{ OSystem::kFeatureCursorMask, "CursorMask" },
	{ OSystem::kFeatureCursorMaskInvert, "CursorMaskInvert" },
	{ OSystem::kFeatureCursorMaskPaletteXorColorXnor, "CursorMaskPaletteXorColorXnor" },
	{ OSystem::kFeatureOverlaySupportsAlpha, "OverlaySupportsAlpha" },
	{ OSystem::kFeatureIconifyWindow, "IconifyWindow" },
	{ OSystem::kFeatureOpenGLForGame, "OpenGLForGame" },
	{ OSystem::kFeatureShadersForGame, "ShadersForGame" },
	{ OSystem::kFeatureVSync, "VSync" },
	{ OSystem::kFeatureDisplayLogFile, "DisplayLogFile" },
	{ OSystem::kFeatureClipboardSupport, "ClipboardSupport" },
	{ OSystem::kFeatureOpenUrl, "OpenUrl" },
	{ OSystem::kFeatureTouchpadMode, "TouchpadMode" },
	{ OSystem::kFeatureKbdMouseSpeed, "KbdMouseSpeed" },
	{ OSystem::kFeatureJoystickDeadzone, "JoystickDeadzone" },
	{ OSystem::kFeatureScalers, "Scalers" },
	{ OSystem::kFeatureShaders, "Shaders" },
	{ OSystem::kFeatureDLC, "DLC" },
	{ OSystem::kFeatureSystemBrowserDialog, "SystemBrowserDialog" },
	{ OSystem::kFeatureNoQuit, "NoQuit" },
	{ OSystem::kFeatureTouchscreen, "Touchscreen" },
	{ OSystem::kFeatureCpuNEON, "CpuNEON" },
	{ OSystem::kFeatureCpuSSE2, "CpuSSE2" },
	{ OSystem::kFeatureCpuSSE41, "CpuSSE41" },
	{ OSystem::kFeatureCpuAVX2, "CpuAVX2" },
	{ OSystem::kFeatureCpuAltivec, "CpuAltivec" },
	{ OSystem::kFeatureRotationMode, "RotationMode" },
	{ OSystem::kFeatureStaleMousePositionWorkaround, "StaleMousePositionWorkaround" },
	{ OSystem::kFeatureNoTrueColor, "NoTrueColor" }
};

static_assert(ARRAYSIZE(kDosFeatureNames) == OSystem::kFeatureNoTrueColor + 1, "an OSystem::Feature is missing from kDosFeatureNames");

} // End of anonymous namespace

void dosLogFeatures() {
	Common::String on, off;
	for (uint index = 0; index < ARRAYSIZE(kDosFeatureNames); index++) {
		Common::String &list = g_system->hasFeature(kDosFeatureNames[index].feature) ? on : off;
		list += ' ';
		list += kDosFeatureNames[index].name;
	}
	debug(1, "FEATURES: on:%s", on.c_str());
	debug(1, "FEATURES: off:%s", off.c_str());

	// The clipboard is the program's own, and there is no browser
	const Common::U32String copied("DOS clipboard test");
	const bool kept = g_system->setTextInClipboard(copied) && g_system->hasTextInClipboard() &&
	                  g_system->getTextFromClipboard() == copied;
	debug(1, "FEATURES: the program's clipboard %s", kept ? "keeps copied text" : "does not keep copied text");
	debug(1, "FEATURES: openUrl() %s", g_system->openUrl("https://www.scummvm.org/") ? "opened a URL" : "opens nothing");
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
