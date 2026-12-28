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

// The message for a machine that is out of memory; no DOS calls, so unit tested on the host

#ifndef BACKENDS_PLATFORM_DOS_MEMORY_H
#define BACKENDS_PLATFORM_DOS_MEMORY_H

#include "common/scummsys.h"

/** Set memory aside, so the program can still leave with a message when none is left: call first in main(). */
void dosReserveMemory();

/**
 * Whether a failed allocation means that the machine is short of memory: DJGPP refuses 2 GB or more outright,
 * a size only a bug or a damaged file asks for.
 */
inline bool dosIsMemoryShortage(size_t requested) {
	return requested != 0 && requested < 0x7FFF0000;
}

/**
 * Write the out of memory message, without using the heap.
 *
 * @param message      where to write it
 * @param messageSize  the size of message, in bytes
 * @param requested    the bytes the failed allocation asked for
 * @param inUse        the bytes the program already uses
 * @param installed    the bytes of RAM the system has for programs, 0 if unknown
 */
inline void dosMemoryMessage(char *message, size_t messageSize, size_t requested, size_t inUse, size_t installed) {
	const uint requestedKB = (uint)((requested + 1023) / 1024);
	const uint inUseKB = (uint)(inUse / 1024);
	char system[80] = "";
	if (installed)
		snprintf(system, sizeof(system), "This system has %u KB of RAM for programs, besides any swap file.\n", (uint)(installed / 1024));

	snprintf(message, messageSize,
	         "ScummVM ran out of memory.\n"
	         "It tried to allocate %u KB more, with %u KB already in use.\n"
	         "%s"
	         "64 MB of RAM or more is recommended.\n",
	         requestedKB, inUseKB, system);
}

#endif
