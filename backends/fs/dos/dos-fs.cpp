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

#include "backends/fs/dos/dos-fs.h"

#include "common/util.h"

#include <ctype.h>  // toupper()
#include <io.h>     // _chmod()
#include <unistd.h> // access()

DOSFilesystemNode::DOSFilesystemNode(const Common::String &path, const Config &config) :
	DrivePOSIXFilesystemNode(toPosixPath(path), config, false) {
	// A drive is a directory already (DrivePOSIXFilesystemNode)
	if (!_isValid)
		setFlags();
}

Common::String DOSFilesystemNode::toPosixPath(const Common::String &path) {
	Common::String posixPath(path);
	posixPath.replace('\\', '/');
	if (posixPath.size() >= 2 && posixPath[1] == ':')
		posixPath.setChar(toupper((unsigned char)posixPath[0]), 0);
	return posixPath;
}

Common::String DOSFilesystemNode::getPath() const {
	Common::String path(_path);
	path.replace('/', '\\');
	return path;
}

bool DOSFilesystemNode::isDrivePath(const Common::String &path) {
	return path.size() == 2 && path[1] == ':' && Common::isAlpha(path[0]);
}

void DOSFilesystemNode::setFlags() {
	// DOS has no attributes for a drive's root directory
	if (_path.size() == 3 && _path.hasSuffix(":/")) {
		_isValid = (access(_path.c_str(), F_OK) == 0);
		_isDirectory = _isValid;
		return;
	}

	// DJGPP's stat() can take 100 ms or more a call; the DOS attributes are far cheaper
	const int attributes = _chmod(_path.c_str(), 0);
	_isValid = (attributes != -1);
	_isDirectory = _isValid && (attributes & 0x10); // the "directory" attribute
}

#endif
