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

#ifndef BACKENDS_PLATFORM_DOS_FILES_H
#define BACKENDS_PLATFORM_DOS_FILES_H

#include "common/archive.h"
#include "common/str.h"
#include "common/str-array.h"

#include "backends/platform/dos/dos-names.h"

/**
 * Add the current folder and its DATA folder, where the data files ScummVM ships
 * (kyra.dat, translations.dat...) are also found by their 8.3 names (TRANSLAT.DAT)
 * when there is no long file name driver.
 */
void dosAddDataFolders(Common::SearchSet &set, int priority);

class DefaultSaveFileManager;

/**
 * The savegame manager. Names that do not fit 8.3 are aliased (dosSaveAliases in
 * dos-names.h), so saves work with or without a long file name driver.
 */
DefaultSaveFileManager *dosCreateSaveFileManager();

/**
 * The name of a screenshot: the SDL backends' own with a long file name driver, an 8.3 one without
 * (dosScreenshotName in dos-names.h).
 *
 * @param target            the running target, or empty in the launcher
 * @param screenshotNumber  the number of the screenshot, from 0
 * @param extension         the file type, without the dot ("png" or "bmp")
 * @return the name, or an empty string once the numbers have run out
 */
Common::String dosScreenshotFileName(const Common::String &target, uint screenshotNumber, const char *extension);

/**
 * Testing aid (SCUMMVM_DOS_FEATURES=1), for the runtime tests: the OSystem features the backend reports, logged as two
 * debug lines (-d1), "FEATURES: on: ..." and "FEATURES: off: ...", each feature by its name without "kFeature"; then
 * whether text copied to the clipboard is kept (the program's own clipboard) and whether openUrl() opens anything.
 */
void dosLogFeatures();

/**
 * The drives the file browser lists above the drive roots: those DOS has and that have a disk in them, found
 * without asking the user for a diskette (dosDriveListing() in dos-drives.h).
 *
 * @param roots  the root folder of each drive is added, as "A:/"
 */
void dosListDrives(Common::StringArray &roots);

/**
 * Self-test (SCUMMVM_DOS_DRIVETEST=1), for the runtime tests: logs the drives listed above C:\, whether that
 * list is the top of the tree, and how long the listing took, as "DRIVETEST: drives A: C: ...".
 */
void dosDriveSelfTest();

/** A language code such as "de_DE" from the country set in CONFIG.SYS (en_US if unknown). */
Common::String dosSystemLanguage();

#endif
