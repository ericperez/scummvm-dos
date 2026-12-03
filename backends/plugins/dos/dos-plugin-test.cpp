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

#if defined(DYNAMIC_MODULES) && defined(USE_DOS_DRIVER)

#include <time.h>

#include "backends/plugins/dos/dos-plugin-test.h"
#include "backends/plugins/dos/dos-provider.h"
#include "base/plugins.h"
#include "common/fs.h"
#include "common/textconsole.h"

namespace {

unsigned millisSince(uclock_t begin) {
	return (unsigned)((uclock() - begin) * 1000 / UCLOCKS_PER_SEC);
}

struct PluginChecks {
	int count;
	bool failed;
	PluginChecks() : count(0), failed(false) {}

	void check(bool condition, const char *what, const Common::String &engine) {
		count++;
		if (!condition) {
			failed = true;
			warning("PLUGINTEST: FAILED %s: %s", engine.c_str(), what);
		}
	}
};

} // End of anonymous namespace

void dosPluginSelfTest(const char *engineIds) {
	PluginChecks checks;
	PluginManager &pm = PluginMan;

	// The memory the test started from: after the first round of everything, so that the one-time costs
	// (directory listings, caches) are not mistaken for a leak
	unsigned baseline = 0;
	int engines = 0;

	#ifndef DETECTION_STATIC
	// The launcher has loaded the detection plug-in already: start from unloaded
	pm.unloadDetectionPlugin();
	for (int round = 0; round < 3; round++) {
		const unsigned before = dosHeapInUse();
		const uclock_t begin = uclock();
		pm.loadDetectionPlugin();
		const unsigned loadMs = millisSince(begin);
		const unsigned loaded = dosHeapInUse();
		const unsigned detectionPlugins = pm.getPlugins(PLUGIN_TYPE_ENGINE_DETECTION).size();
		checks.check(detectionPlugins > 0, "the detection plug-in gives engine detection plug-ins", "detection");

		const uclock_t unloadBegin = uclock();
		pm.unloadDetectionPlugin();
		const unsigned unloadMs = millisSince(unloadBegin);
		checks.check(pm.getPlugins(PLUGIN_TYPE_ENGINE_DETECTION).empty(), "no engine detection plug-ins are left after unloading", "detection");

		warning("PLUGINTEST: detection round %d: %u detection plug-ins, load %u ms (%u KB), unload %u ms, %d KB not given back",
		        round + 1, detectionPlugins, loadMs, (loaded - before) / 1024, unloadMs, (int)(dosHeapInUse() - before) / 1024);
		if (round == 0)
			baseline = dosHeapInUse();
	}
	checks.check((int)(dosHeapInUse() - baseline) < 256 * 1024, "loading and unloading the detection plug-in does not leak", "detection");
	#endif

	Common::String list(engineIds);

	// "all": every engine plug-in file in the PLUGINS folder, one round each, by its file name (the name is cut to
	// 8 characters like the file's, so it finds that file)
	const bool all = list == "all";
	if (all) {
		list.clear();
		Common::FSList files;
		Common::FSNode("PLUGINS").getChildren(files, Common::FSNode::kListFilesOnly);
		for (const auto &file : files) {
			Common::String name = file.getName();
			name.toLowercase();
			if (!name.hasSuffix(".dxe"))
				continue;
			name = name.substr(0, name.size() - 4);
			if (name == "detectio")
				continue;
			list += (list.empty() ? "" : ",") + name;
		}
	}
	const int rounds = all ? 1 : 3;

	while (!list.empty()) {
		const uint comma = list.findFirstOf(',');
		const Common::String id = list.substr(0, comma == Common::String::npos ? list.size() : comma);
		list = comma == Common::String::npos ? Common::String() : list.substr(comma + 1);
		engines++;

		unsigned engineBaseline = 0;
		for (int round = 0; round < rounds; round++) {
			const unsigned before = dosHeapInUse();
			const uclock_t begin = uclock();
			const bool loaded = pm.loadPluginFromEngineId(id);
			const unsigned loadMs = millisSince(begin);
			const unsigned used = dosHeapInUse() - before;
			checks.check(loaded, "the engine plug-in is found by its id and loads", id);
			if (!loaded)
				break;

			checks.check(pm.getPlugins(PLUGIN_TYPE_ENGINE).size() == 1, "exactly one engine plug-in is in memory", id);
			if (pm.getPlugins(PLUGIN_TYPE_ENGINE).size() == 1) {
				const Plugin *plugin = pm.getPlugins(PLUGIN_TYPE_ENGINE)[0];
				checks.check(plugin->getType() == PLUGIN_TYPE_ENGINE, "it is an engine plug-in", id);
			}

			const uclock_t unloadBegin = uclock();
			pm.unloadPluginsExcept(PLUGIN_TYPE_ENGINE, nullptr, false);
			const unsigned unloadMs = millisSince(unloadBegin);
			checks.check(pm.getPlugins(PLUGIN_TYPE_ENGINE).empty(), "no engine plug-in is in memory after unloading", id);

			const int left = (int)(dosHeapInUse() - before);
			warning("PLUGINTEST: %s round %d: load %u ms, %u KB in use, unload %u ms, %d KB not given back", id.c_str(),
			        round + 1, loadMs, used / 1024, unloadMs, left / 1024);
			if (round == 0)
				engineBaseline = dosHeapInUse();
		}
		if (rounds > 1)
			checks.check((int)(dosHeapInUse() - engineBaseline) < 256 * 1024, "loading and unloading again does not leak", id);
	}

	// Over the whole run the heap must not have grown by more than a little (the first load of each engine may keep
	// a few things, like a directory listing)
	if (all)
		checks.check((int)(dosHeapInUse() - baseline) < 2 * 1024 * 1024, "loading and unloading every plug-in once leaves the heap where it was", "all");

	if (checks.failed)
		warning("PLUGINTEST: FAILED (%d checks)", checks.count);
	else
		warning("PLUGINTEST: OK %d checks, %d engines", checks.count, engines);
}

#endif // defined(DYNAMIC_MODULES) && defined(USE_DOS_DRIVER)
