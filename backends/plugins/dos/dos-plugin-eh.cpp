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

// Linked into every DOS plug-in (DXE3 module) by backends/platform/dos/dxe-link.sh, not into the program.
//
// DJGPP's dlopen() does not register a module's exception unwind tables, so an exception thrown in a
// plug-in would terminate the program. This registers them (marked by dxe.ld with ___EH_FRAME_BEGIN__)
// before the module's constructors run, and deregisters them after its destructors.
//
// It also gives the module an atexit() of its own. DJGPP's compiler registers the destructor of a function-local
// static object with atexit(), and the program's atexit() would keep it until exit(), long after dlclose() freed
// the module: leaving the program then jumped into freed memory (a page fault on quitting, once that memory had
// been used again). The module's handlers are run when it is unloaded instead, like __cxa_finalize() does for a
// shared library (see backends/plugins/elf/cxa-atexit.cpp).

#include <stdlib.h>

extern "C" {
	extern char __EH_FRAME_BEGIN__[];
	void __register_frame_info(const void *begin, void *object);
	void *__deregister_frame_info(const void *begin);
}

namespace {

// The runtime's bookkeeping for the registered tables (the size of libgcc's "struct object")
char g_unwindObject[64];

typedef void (*AtExitHandler)(void);

// The handlers registered with the module's atexit(), oldest first (zero-initialized: no constructor needed)
AtExitHandler *g_atExitHandlers;
int g_atExitCount;
int g_atExitCapacity;

void registerUnwindTables() __attribute__((constructor(101)));
void deregisterUnwindTables() __attribute__((destructor(101)));
// Before the unwind tables go (destructors of a lower priority run later)
void runAtExitHandlers() __attribute__((destructor(102)));

void registerUnwindTables() {
	__register_frame_info(__EH_FRAME_BEGIN__, g_unwindObject);
}

void deregisterUnwindTables() {
	__deregister_frame_info(__EH_FRAME_BEGIN__);
}

void runAtExitHandlers() {
	// Newest first, as exit() does; a handler may register another one
	while (g_atExitCount > 0) {
		g_atExitCount--;
		g_atExitHandlers[g_atExitCount]();
	}
	free(g_atExitHandlers);
	g_atExitHandlers = nullptr;
	g_atExitCapacity = 0;
}

} // End of anonymous namespace

// Takes the place of the program's atexit() for everything linked into this module
extern "C" int atexit(void (*handler)(void)) {
	if (g_atExitCount == g_atExitCapacity) {
		const int newCapacity = g_atExitCapacity ? g_atExitCapacity * 2 : 16;
		AtExitHandler *grown = (AtExitHandler *)realloc(g_atExitHandlers, newCapacity * sizeof(AtExitHandler));
		if (!grown)
			return -1;
		g_atExitHandlers = grown;
		g_atExitCapacity = newCapacity;
	}
	g_atExitHandlers[g_atExitCount++] = handler;
	return 0;
}
