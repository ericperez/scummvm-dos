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

#if defined(__DJGPP__)

// Disable symbol overrides so that we can use system headers.
#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "backends/fs/dos/dos-fs-factory.h"
#include "backends/fs/dos/dos-fs.h"

#include <dos.h>    // getdfree()
#include <unistd.h> // getcwd()

AbstractFSNode *DOSFilesystemFactory::makeRootFileNode() const {
	return new DOSFilesystemNode(_config);
}

AbstractFSNode *DOSFilesystemFactory::makeCurrentDirectoryFileNode() const {
	char buf[MAXPATHLEN];
	return getcwd(buf, MAXPATHLEN) ? new DOSFilesystemNode(buf, _config) : makeRootFileNode();
}

AbstractFSNode *DOSFilesystemFactory::makeFileNodePath(const Common::String &path) const {
	assert(!path.empty());
	return new DOSFilesystemNode(path, _config);
}

bool DOSFilesystemFactory::DrivesConfig::getDrives(AbstractFSList &list, bool hidden) const {
	// Asked each time the drives are listed, like the Windows port does
	for (int drive = 1; drive <= 26; drive++) {
		struct dfree driveSpace;
		getdfree(drive, &driveSpace);
		if (driveSpace.df_sclus == 0xFFFF) // Not a valid drive
			continue;

		char driveName[] = "A:";
		driveName[0] += drive - 1;
		list.push_back(new DOSFilesystemNode(driveName, *this));
	}
	return true;
}

bool DOSFilesystemFactory::DrivesConfig::isDrive(const Common::String &path) const {
	return DOSFilesystemNode::isDrivePath(path);
}

#endif
