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

#ifndef BACKEND_DOS_SAVES_H
#define BACKEND_DOS_SAVES_H

#include "common/array.h"
#include "common/str.h"
#include "common/str-array.h"

#include "backends/saves/default/default-saves.h"

/**
 * Savegame names the disk can hold, whatever the name asked for (see dosSaveAliases()).
 * It makes no DOS calls, so it is unit tested on the host.
 */
class DOSSaveFileManager : public DefaultSaveFileManager {
public:
	/** @param longNames says whether the system can hold long file names (a long file name driver is loaded) */
	explicit DOSSaveFileManager(bool (*longNames)());

	Common::StringArray listSavefiles(const Common::String &pattern) override;
	Common::InSaveFile *openForLoading(const Common::String &name) override;
	Common::InSaveFile *openRawFile(const Common::String &name) override;
	Common::OutSaveFile *openForSaving(const Common::String &name, bool compress = true) override;
	bool removeSavefile(const Common::String &name) override;
	bool exists(const Common::String &name) override;

private:
	bool (*_longNames)();

	static bool contains(const Common::Array<Common::String> &list, const Common::String &name);

	/**
	 * The name of the file that holds the save called `name`, or `name` if there is none yet.
	 *
	 * Without a long file name driver DOS cuts a long name to 8.3 when it is asked for, and so can find another
	 * save's file under it: the long name is asked for only with a driver, and an alias only if it is this save's
	 * (ownsAlias()).
	 */
	Common::String existingName(const Common::String &name);

	/**
	 * Whether an alias of a save's name (dosSaveAliases()) can only be that save's. It is not when another
	 * configured target's save of the same kind has the same alias ("monkey2-vga.000" and "monkey2-ega.000" are
	 * both cut to "monkey2-.000"; the port's own hashed names of two targets can be the same too, if seldom), nor,
	 * for a name cut by Windows or by DJGPP, when the extension had to be cut ("x.s100" cut to "x.s10" is the name
	 * of save 10) or the cut drops text the save has after its target ("testbed-first.000" and "testbed-other.000"
	 * are both cut to "testbed-.000").
	 *
	 * @param name     the save's long name, such as "monkey2-vga.000"
	 * @param aliases  its aliases, from dosSaveAliases()
	 * @param index    the alias asked about
	 * @return whether the file of that name can be taken for this save
	 */
	static bool ownsAlias(const Common::String &name, const Common::Array<Common::String> &aliases, uint index);
};

#endif
