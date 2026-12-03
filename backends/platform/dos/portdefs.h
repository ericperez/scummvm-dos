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

#ifndef BACKENDS_PLATFORM_DOS_PORTDEFS_H
#define BACKENDS_PLATFORM_DOS_PORTDEFS_H

// The headers common/scummsys.h includes for the other ports
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stddef.h>
#include <assert.h>
#include <ctype.h>

#define __STDC_CONSTANT_MACROS
#define __STDC_FORMAT_MACROS
#define __STDC_LIMIT_MACROS
#include <inttypes.h>

#include <limits.h>
#include <math.h>
#include <wchar.h>

#include <new>
#include <limits>

// DJGPP's <math.h> defines PI, which clashes with names in the engines (such as the Hypno grammar's PI token)
#ifdef PI
	#undef PI
#endif

// DJGPP has no nearbyint() or nearbyintf(); rint() and rintf() round the same way, as the rounding mode is
// never changed
#define nearbyint rint
#define nearbyintf rintf

// The local web server's buffer for each of its 10 clients (backends/networking/sdl_net/client.h): memory a game
// could use, and the TCP/IP stack never has this much to give at once
#define CLIENT_BUFFER_SIZE 128 * 1024

// DJGPP's C library has no wide-character string functions such as wcslen()
#define wcslen dosWcslen
static inline size_t dosWcslen(const wchar_t *string) {
	const wchar_t *end = string;
	while (*end)
		end++;
	return (size_t)(end - string);
}

#endif
