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

#ifndef DOS_FILESYSTEM_H
#define DOS_FILESYSTEM_H

#include "backends/fs/posix-drives/posix-drives-fs.h"

/**
 * Implementation of the ScummVM file system API for DOS, based on DrivePOSIX: the top-level directory lists the
 * drives, paths may be typed with backslashes, and a node's flags come from the DOS file attributes rather than
 * stat(), which is slow with DJGPP.
 *
 * Parts of this class are documented in the base interface class, AbstractFSNode.
 */
class DOSFilesystemNode final : public DrivePOSIXFilesystemNode {
protected:
	AbstractFSNode *makeNode() const override {
		return new DOSFilesystemNode(_config);
	}
	AbstractFSNode *makeNode(const Common::String &path) const override {
		return new DOSFilesystemNode(path, _config);
	}

public:
	DOSFilesystemNode(const Config &config) : DrivePOSIXFilesystemNode(config) {}
	DOSFilesystemNode(const Common::String &path, const Config &config);

	/**
	 * A DOS path as the POSIX nodes take it: slashes for backslashes and the drive letter in capitals, as the
	 * drives are listed.
	 */
	static Common::String toPosixPath(const Common::String &path);

	/** Whether a path (slashes, normalized) is a drive such as "C:". */
	static bool isDrivePath(const Common::String &path);

	Common::String getPath() const override;

protected:
	void setFlags() override;
};

#endif
