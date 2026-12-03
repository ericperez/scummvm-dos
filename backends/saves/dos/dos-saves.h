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
 * Provides a savefile manager implementation for DOS, which keeps saves whose
 * names do not fit 8.3 under names that do (see dosSaveAliases()).
 */
class DOSSaveFileManager : public DefaultSaveFileManager {
public:
	/**
	 * @param longNames returns whether a long file name driver is loaded
	 */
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

	/** The file that holds the save `name`: the name itself, or an alias that is this save's. */
	Common::String existingName(const Common::String &name);

	/** Whether aliases[index] of `name` can only be this save's, not another target's or save's. */
	static bool ownsAlias(const Common::String &name, const Common::Array<Common::String> &aliases, uint index);
};

#endif
