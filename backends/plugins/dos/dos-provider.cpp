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

// DXE3 plug-ins, loaded by DJGPP's dlopen() into heap memory; their unresolved symbols come from the
// program's export table (backends/platform/dos/dos-exports.c, made by dos.mk)

#define FORBIDDEN_SYMBOL_ALLOW_ALL
#include "common/scummsys.h"

#if defined(DYNAMIC_MODULES) && defined(USE_DOS_DRIVER)

#include <dlfcn.h>
#include <time.h>

#include "backends/platform/dos/dos-openmpt.h"
#include "backends/plugins/dos/dos-provider.h"
#include "backends/plugins/dynamic-plugin.h"
#include "backends/platform/dos/dos-testing.h"
#include "common/config-manager.h"
#include "common/fs.h"
#include "common/textconsole.h"

#include <stdlib.h>
#include <string.h>

// DJGPP's mallinfo(), declared only in libc/malldbg.h: the same layout, under a name of its own
extern "C" {
	struct DosMallinfo {
		int arena;    ///< total space being managed
		int ordblks;
		int smblks;
		int hblks;
		int hblkhd;
		int usmblks;
		int fsmblks;
		int uordblks; ///< heap space in use
		int fordblks; ///< space in the free lists
		int keepcost;
	};
	struct DosMallinfo mallinfo(void);
}

namespace {

// SCUMMVM_DOS_PLUGLOG=1: say in the log what each plug-in takes to load, and what it gives back
int g_logState = -1;

bool pluginLogging() {
	if (g_logState < 0)
		g_logState = dosTestingAids().plugLog ? 1 : 0;
	return g_logState == 1;
}

unsigned heapInUse() {
	struct DosMallinfo info = mallinfo();
	return (unsigned)info.uordblks;
}

unsigned millisSince(uclock_t begin) {
	return (unsigned)((uclock() - begin) * 1000 / UCLOCKS_PER_SEC);
}

class DOSPlugin : public DynamicPlugin {
protected:
	void *_dlHandle;
	unsigned _heapBefore;

	VoidFunc findSymbol(const char *symbol) override {
		// The name without DJGPP's leading underscore first, then with it
		void *func = dlsym(_dlHandle, symbol);
		if (!func) {
			Common::String prefixed = Common::String("_") + symbol;
			func = dlsym(_dlHandle, prefixed.c_str());
		}
		if (!func)
			warning("Failed loading symbol '%s' from plugin '%s' (%s)", symbol, _filename.toString(Common::Path::kNativeSeparator).c_str(), dlerror());

		// See posix-provider.cpp: a function pointer from dlsym's void pointer
		assert(sizeof(VoidFunc) == sizeof(func));
		VoidFunc tmp;
		memcpy(&tmp, &func, sizeof(VoidFunc));
		return tmp;
	}

public:
	DOSPlugin(const Common::Path &filename) : DynamicPlugin(filename), _dlHandle(nullptr), _heapBefore(0) {}

	bool loadPlugin() override {
		assert(!_dlHandle);
		const Common::String path = _filename.toString(Common::Path::kNativeSeparator);
		const uclock_t begin = uclock();
		_heapBefore = heapInUse();

		_dlHandle = dlopen(path.c_str(), RTLD_LAZY);
		if (!_dlHandle) {
			warning("Failed loading plugin '%s' (%s)", path.c_str(), dlerror());
			return false;
		}

		if (pluginLogging())
			warning("DOSPLUGIN: dlopen of %s done, asking it for its plug-in object", _filename.baseName().c_str());

		if (!DynamicPlugin::loadPlugin()) {
			unloadPlugin();
			return false;
		}

		if (pluginLogging())
			warning("DOSPLUGIN: loaded %s in %u ms, %u KB of memory", _filename.baseName().c_str(), millisSince(begin),
			        (heapInUse() - _heapBefore) / 1024);
		return true;
	}

	void unloadPlugin() override {
		const uclock_t begin = uclock();
		const unsigned heapLoaded = heapInUse();

		DynamicPlugin::unloadPlugin();
		if (_dlHandle) {
			if (dlclose(_dlHandle) != 0)
				warning("Failed unloading plugin '%s' (%s)", _filename.toString(Common::Path::kNativeSeparator).c_str(), dlerror());
			_dlHandle = nullptr;

			if (pluginLogging())
				warning("DOSPLUGIN: unloaded %s in %u ms, %d KB of memory given back", _filename.baseName().c_str(),
				        millisSince(begin), (int)((int)heapLoaded - (int)heapInUse()) / 1024);
		}

		// An engine with tracker music leaves with its plug-in
		dosOpenMPTRelease();
	}
};

} // End of anonymous namespace

unsigned dosHeapInUse() {
	return heapInUse();
}

Plugin *DOSPluginProvider::createPlugin(const Common::FSNode &node) const {
	if (pluginLogging())
		warning("DOSPLUGIN: found %s", node.getName().c_str());
	return new DOSPlugin(node.getPath());
}

bool DOSPluginProvider::isPluginFilename(const Common::FSNode &node) const {
	Common::String name = node.getName();
	// Tracker music (dos-openmpt.cpp), in the program's folder, which is searched for plug-ins too
	if (name.equalsIgnoreCase(kDosOpenMPTFile))
		return false;
	name.toLowercase();
	#ifdef PLUGIN_SUFFIX
	return name.hasSuffix(PLUGIN_SUFFIX);
	#else
	return true;
	#endif
}

void DOSPluginProvider::addCustomDirectories(Common::FSList &dirs) const {
	// Like the data files, relative to the folder the program is run in
	dirs.push_back(Common::FSNode("PLUGINS"));
}

#endif // defined(DYNAMIC_MODULES) && defined(USE_DOS_DRIVER)
