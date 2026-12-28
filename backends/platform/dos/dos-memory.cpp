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

// Leaves the program with a message when an allocation fails, instead of crashing on the null pointer. The linker's
// --wrap (module.mk) sends the malloc() calls of the program, its libraries and its plug-ins here.
#define FORBIDDEN_SYMBOL_ALLOW_ALL
#include "common/scummsys.h"

#if defined(USE_DOS_DRIVER)

#include <dpmi.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "common/system.h"

#include "backends/platform/dos/dos-memory.h"
#include "backends/platform/dos/dos-testing.h"

extern "C" {
	extern char end; ///< the end of the program's image, from the linker

	void *__real_malloc(size_t size);
	void *__real_calloc(size_t count, size_t size);
	void *__real_realloc(void *block, size_t size);
	void *__wrap_malloc(size_t size);
	void *__wrap_calloc(size_t count, size_t size);
	void *__wrap_realloc(void *block, size_t size);
}

namespace {

enum { kReserveSize = 64 * 1024 };

void *g_reserve = nullptr;
char g_message[256];

size_t installedMemory() {
	__dpmi_free_mem_info info;
	unsigned long pageSize;
	if (__dpmi_get_free_memory_information(&info) != 0 || info.total_number_of_physical_pages == 0xFFFFFFFF)
		return 0;
	if (__dpmi_get_page_size(&pageSize) != 0)
		pageSize = 4096;
	return info.total_number_of_physical_pages * pageSize;
}

void outOfMemory(size_t requested) {
	// Failed again while leaving
	if (g_message[0]) {
		fputs(g_message, stderr);
		_exit(1);
	}

	dosMemoryMessage(g_message, sizeof(g_message), requested, (size_t)&end + dosHeapInUse(), installedMemory());
	free(g_reserve);
	g_reserve = nullptr;

	if (g_system) {
		// As error(), without its handlers: the debugger needs memory
		g_system->logMessage(LogMessageType::kError, g_message);
		g_system->fatalError();
	}
	fputs(g_message, stderr);
	_exit(1);
}

} // End of anonymous namespace

void dosReserveMemory() {
	g_reserve = malloc(kReserveSize);
}

void *__wrap_malloc(size_t size) {
	void *block = __real_malloc(size);
	if (!block && dosIsMemoryShortage(size))
		outOfMemory(size);
	return block;
}

void *__wrap_calloc(size_t count, size_t size) {
	void *block = __real_calloc(count, size);
	if (!block && (!size || count <= (size_t)-1 / size) && dosIsMemoryShortage(count * size))
		outOfMemory(count * size);
	return block;
}

void *__wrap_realloc(void *block, size_t size) {
	void *newBlock = __real_realloc(block, size);
	if (!newBlock && dosIsMemoryShortage(size))
		outOfMemory(size);
	return newBlock;
}

#endif /* USE_DOS_DRIVER */
