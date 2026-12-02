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

#if !defined(DISABLE_DEFAULT_SAVEFILEMANAGER)

#include "common/scummsys.h"
#include "common/config-manager.h"
#include "common/textconsole.h"

#include "backends/saves/dos/dos-saves.h"
#include "backends/platform/dos/dos-names.h"

DOSSaveFileManager::DOSSaveFileManager(bool (*longNames)()) : _longNames(longNames) {
}

Common::StringArray DOSSaveFileManager::listSavefiles(const Common::String &pattern) {
	Common::StringArray result = DefaultSaveFileManager::listSavefiles(pattern);

	// For a fixed base ("bladerunner-win.###"), list its 8.3 aliases (blader~1.000) by long name
	uint dot = pattern.findLastOf('.');
	if (dot == Common::String::npos)
		return result;
	Common::String base(pattern.c_str(), dot);
	if (base.findFirstOf("*?#\\") != Common::String::npos)
		return result;

	Common::StringArray all = DefaultSaveFileManager::listSavefiles("*");
	for (const auto &file : all) {
		uint fdot = file.findLastOf('.');
		if (fdot == Common::String::npos)
			continue;
		Common::String longName = base + file.substr(fdot);
		if (dosNameFits83(longName) || !longName.matchString(pattern, true) || contains(result, longName))
			continue;

		Common::Array<Common::String> aliases;
		dosSaveAliases(longName, aliases);
		for (uint index = 0; index < aliases.size(); index++) {
			if (aliases[index].equalsIgnoreCase(file) && ownsAlias(longName, aliases, index)) {
				result.push_back(longName);
				break;
			}
		}
	}
	return result;
}

Common::InSaveFile *DOSSaveFileManager::openForLoading(const Common::String &name) {
	return DefaultSaveFileManager::openForLoading(existingName(name));
}

Common::InSaveFile *DOSSaveFileManager::openRawFile(const Common::String &name) {
	return DefaultSaveFileManager::openRawFile(existingName(name));
}

Common::OutSaveFile *DOSSaveFileManager::openForSaving(const Common::String &name, bool compress) {
	Common::String onDisk = existingName(name);
	if (onDisk == name && !dosNameFits83(name) && !_longNames()) {
		// No long names here: take the name that a system with long names will find too
		Common::Array<Common::String> aliases;
		dosSaveAliases(name, aliases);
		if (!ownsAlias(name, aliases, 0)) {
			warning("Cannot save '%s': without long file names its name, %s, is another target's too; rename one of them",
			        name.c_str(), aliases[0].c_str());
			return nullptr;
		}
		onDisk = aliases[0];
	}
	return DefaultSaveFileManager::openForSaving(onDisk, compress);
}

bool DOSSaveFileManager::removeSavefile(const Common::String &name) {
	return DefaultSaveFileManager::removeSavefile(existingName(name));
}

bool DOSSaveFileManager::exists(const Common::String &name) {
	return DefaultSaveFileManager::exists(existingName(name));
}

bool DOSSaveFileManager::contains(const Common::Array<Common::String> &list, const Common::String &name) {
	for (const auto &item : list)
		if (item.equalsIgnoreCase(name))
			return true;
	return false;
}

Common::String DOSSaveFileManager::existingName(const Common::String &name) {
	if (dosNameFits83(name))
		return name;
	if (_longNames() && DefaultSaveFileManager::exists(name))
		return name;

	Common::Array<Common::String> aliases;
	dosSaveAliases(name, aliases);
	for (uint index = 0; index < aliases.size(); index++)
		if (ownsAlias(name, aliases, index) && DefaultSaveFileManager::exists(aliases[index]))
			return aliases[index];
	return name;
}

bool DOSSaveFileManager::ownsAlias(const Common::String &name, const Common::Array<Common::String> &aliases, uint index) {
	const uint dot = name.findLastOf('.');
	if (index > 0 && dot != Common::String::npos && name.size() - dot - 1 > 3)
		return false;

	// The configured target the name starts with (the longest), and what follows it
	Common::String target;
	for (const auto &domain : ConfMan.getGameDomains())
		if (domain._key.size() > target.size() && name.hasPrefixIgnoreCase(domain._key))
			target = domain._key;
	if (target.empty())
		return true;
	const Common::String suffix(name.c_str() + target.size());

	// A cut alias drops the end of the base: if that is the save's own text after the target ("-first" in
	// "testbed-first.000"), another save of the same target ("testbed-other.000") is cut to the same name
	const uint suffixDot = suffix.findLastOf('.');
	const uint suffixBaseLength = (suffixDot == Common::String::npos) ? suffix.size() : suffixDot;
	if (index > 0 && suffixBaseLength > 0)
		return false;

	for (const auto &domain : ConfMan.getGameDomains()) {
		if (domain._key.equalsIgnoreCase(target))
			continue;
		Common::Array<Common::String> otherAliases;
		dosSaveAliases(domain._key + suffix, otherAliases);
		if (otherAliases.size() > index && otherAliases[index].equalsIgnoreCase(aliases[index]))
			return false;
	}
	return true;
}

#endif
