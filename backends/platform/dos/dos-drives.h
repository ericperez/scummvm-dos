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

// Which drive letters the file browser lists; no DOS calls, so unit tested on the host

#ifndef BACKENDS_PLATFORM_DOS_DRIVES_H
#define BACKENDS_PLATFORM_DOS_DRIVES_H

#include "common/str.h"

/** What DOS says about a drive letter without reading its disk (INT 21h, AX=4408h, 4409h and 440Eh) */
struct DosDriveInfo {
	bool exists;        ///< AX=4409h did not fail: DOS has this letter
	bool removable;     ///< AX=4408h: a floppy or other removable disk
	bool remote;        ///< AX=4409h: a network drive or a CD-ROM drive (MSCDEX)
	uint activeLetter;  ///< AX=440Eh: 0 if the drive has a single letter, else the letter in use (1 = A:)

	DosDriveInfo() : exists(false), removable(false), remote(false), activeLetter(0) {}
};

enum DosDriveListing {
	kDosDriveHidden,    ///< no such drive, or the second letter of a drive already listed
	kDosDriveListed,    ///< a hard disk: always ready
	kDosDriveIfReady    ///< removable, network or CD-ROM: listed only if its disk can be read
};

/**
 * Whether the drive browser lists a drive letter.
 *
 * A single floppy drive is both A: and B:, and using the letter DOS is not using makes it ask for the
 * diskette to be swapped; so of the letters a drive shares only the first is listed.
 *
 * @param drive  the drive (1 = A:)
 * @param info   what DOS says about it
 */
inline DosDriveListing dosDriveListing(uint drive, const DosDriveInfo &info) {
	if (!info.exists)
		return kDosDriveHidden;
	if (info.activeLetter != 0 && info.activeLetter < drive)
		return kDosDriveHidden;
	if (info.removable || info.remote)
		return kDosDriveIfReady;
	return kDosDriveListed;
}

/**
 * Whether DOS has to be told to use this letter of a shared drive (INT 21h, AX=440Fh) before its disk is read,
 * so it does not ask for the diskette to be swapped: the first letter is listed while DOS is using another.
 */
inline bool dosDriveNeedsLetter(uint drive, const DosDriveInfo &info) {
	return info.activeLetter != 0 && info.activeLetter != drive;
}

/** The root folder of a drive (1 = A:), as the file nodes keep it: "A:/" */
inline Common::String dosDriveRoot(uint drive) {
	Common::String root("A:/");
	root.setChar('A' + drive - 1, 0);
	return root;
}

#endif
