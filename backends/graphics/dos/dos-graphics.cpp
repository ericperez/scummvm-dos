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

// This file talks directly to VGA hardware, so allow every system symbol.
#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include <dpmi.h>
#include <pc.h>
#include <stdlib.h>
#include <string.h>
#include <sys/movedata.h>
#include <time.h>

#include "backends/graphics/dos/dos-graphics.h"
#include "backends/platform/dos/dos-files.h"
#include "backends/events/dos/dos-input.h"
#include "backends/platform/dos/dos-backend.h"

#include "backends/keymapper/action.h"
#include "backends/keymapper/keymap.h"
#include "backends/platform/dos/dos-testing.h"

#include "common/config-manager.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/rect.h"
#include "common/str.h"
#include "common/textconsole.h"
#include "common/translation.h"
#include "common/util.h"
#include "engines/engine.h"
#include "graphics/blit.h"
#include "graphics/surface.h"
#ifdef USE_PNG
#include "image/png.h"
#else
#include "image/bmp.h"
#endif

static const uint32 kVideoMemory = 0xA0000;

static DOSGraphicsManager *g_instance = nullptr;

// A pixel of one to four bytes, in the byte order Graphics::Surface keeps it in
static inline uint32 dosReadPixel(const byte *src, int bytesPerPixel) {
	switch (bytesPerPixel) {
	case 2:
		return READ_UINT16(src);
	case 3:
		return READ_UINT24(src);
	case 4:
		return READ_UINT32(src);
	default:
		return *src;
	}
}

static inline void dosWritePixel(byte *dst, int bytesPerPixel, uint32 color) {
	switch (bytesPerPixel) {
	case 2:
		WRITE_UINT16(dst, color);
		break;
	case 3:
		WRITE_UINT24(dst, color);
		break;
	case 4:
		WRITE_UINT32(dst, color);
		break;
	default:
		*dst = (byte)color;
		break;
	}
}

// Called by exit(), so that an error() in the middle of a game does not
// leave the machine in a graphics mode.
static void restoreTextModeAtExit() {
	if (g_instance)
		g_instance->restoreTextMode();
}

DOSGraphicsManager::DOSGraphicsManager() :
	_modeSet(false),
	_startupLogged(false),
	_screenChangeID(0),
	_physW(kVgaWidth), _physH(kVgaHeight), _useVesa(false), _modeX(false),
	_gameModeW(kVgaWidth), _gameModeH(kVgaHeight),
	_offX(0), _offY(0), _shakeX(0), _shakeY(0), _gameScale(1),
	_pending(false), _pendingW(0), _pendingH(0), _pendingFormatOk(true),
	_cursorPaletteEnabled(false),
	_overlayVisible(false), _overlayRaised(false), _raiseOverlay(false),
	_cursor(nullptr), _cursorW(0), _cursorH(0), _hotX(0), _hotY(0),
	_cursorSource(nullptr), _cursorSourceW(0), _cursorSourceH(0), _cursorSourceHotX(0), _cursorSourceHotY(0),
	_cursorScaleX(0), _cursorScaleY(0), _cursorFactorX(0), _cursorFactorY(0),
	_keycolor(0), _cursorVisible(false), _cursorMapDirty(true),
	_hostMouseX(kVgaWidth / 2), _hostMouseY(kVgaHeight / 2),
	_dirtyCount(0), _dirtyAll(true), _cursorDirty(true),
	_verify(false), _verifyBuf(nullptr), _vramBuf(nullptr), _verifyFrames(0), _verifyBad(0),
	_shotInterval(0), _shotNext(0), _shotCount(0) {
	memset(_palette, 0, sizeof(_palette));
	_palettePending = false;
	_dacKnown = false;
	_bigBlitTicks = 0;
	_flipping = false;
	_romFontLoaded = false;
	_lastFlip = 0;
	memset(_cursorPalette, 0, sizeof(_cursorPalette));
	for (int i = 0; i < 256; i++)
		_cursorMap[i] = i;

	// Big enough for a game's screen; grows if the menus get a bigger mode
	_compositeSize = kMaxWidth * kMaxHeight;
	_composite = new byte[_compositeSize];
	memset(_composite, 0, _compositeSize);

	_bannerLayout = dosBannerLayout(kVgaWidth, kVgaHeight);
	_bannerBlank = false;
	_guiModeChosen = false;
	_guiModeValid = false;
	_guiW = _guiH = 0;
	_fittingNoted = false;

	#ifdef USE_RGB_COLOR
	_physBpp = 1;
	_physFormat = Graphics::PixelFormat::createFormatCLUT8();
	_directCount = 0;
	_directListed = false;
	_pendingFormat = Graphics::PixelFormat::createFormatCLUT8();
	_lutGame = nullptr;
	_lutOverlay = nullptr;
	memset(_cursorMapDirect, 0, sizeof(_cursorMapDirect));
	_cursorBpp = 1;
	_cursorFormat = Graphics::PixelFormat::createFormatCLUT8();
	_guiBpp = 8;
	_guiRedPos = 11;
	_dither = false;
	memset(_ditherR, 0, sizeof(_ditherR));
	memset(_ditherG, 0, sizeof(_ditherG));
	memset(_ditherB, 0, sizeof(_ditherB));
	memset(_plainR, 0, sizeof(_plainR));
	memset(_plainG, 0, sizeof(_plainG));
	memset(_plainB, 0, sizeof(_plainB));
	#endif

	_overlay.create(_physW, _physH, getOverlayFormat());
	memset(_overlay.getPixels(), 0, _overlay.pitch * _overlay.h);

	const char *shots = dosTestingAids().shots;
	if (shots && atoi(shots) > 0) {
		_shotInterval = (uint64)atoi(shots) * UCLOCKS_PER_SEC;
		_shotNext = (uint64)uclock() + _shotInterval;
	}

	_verify = debugChannelSet(-1, kDebugLevelGGraphics);
	if (_verify) {
		#ifdef USE_RGB_COLOR
		// room for four bytes a pixel
		_verifyBuf = new byte[kGuiMaxWidth * kGuiMaxHeight * 4];
		_vramBuf = new byte[kGuiMaxWidth * kGuiMaxHeight * 4];
		#else
		_verifyBuf = new byte[kGuiMaxWidth * kGuiMaxHeight];
		_vramBuf = new byte[kGuiMaxWidth * kGuiMaxHeight];
		#endif
	}

	g_instance = this;
	atexit(restoreTextModeAtExit);
}

DOSGraphicsManager::~DOSGraphicsManager() {
	restoreTextMode();
	if (g_instance == this)
		g_instance = nullptr;

	_screen.free();
	_overlay.free();
	delete[] _cursor;
	delete[] _cursorSource;
	delete[] _composite;
	delete[] _verifyBuf;
	delete[] _vramBuf;
	#ifdef USE_RGB_COLOR
	delete[] _lutGame;
	delete[] _lutOverlay;
	#endif
}

// Switch the physical screen: VGA mode 13h for 320x200, a VESA mode for
// anything bigger (320x240 without one: Mode X).
bool DOSGraphicsManager::setPhysicalMode(int width, int height) {
	_banner.clear();
	_bannerBlank = false;
	#ifdef USE_RGB_COLOR
	// A high color screen of the same size is a different mode
	if (_modeSet && _physBpp == 1 && _physW == width && _physH == height)
		return true;
	#else
	if (_modeSet && _physW == width && _physH == height)
		return true;
	#endif

	_flipping = false;
	if (width == kVgaWidth && height == kVgaHeight) {
		const bool fromVesa = _useVesa;
		_vesa.release();
		_useVesa = false;
		_modeX = false;
		setVgaMode13(fromVesa);
	} else {
		const bool fromVesa = _useVesa;
		_vesa.setPageLimit(pageFlipWanted() ? 2 : 1);
		if (_vesa.setMode(width, height)) {
			_useVesa = true;
			_modeX = false;
			// In a graphics mode first, so that its message goes to the log only
			_modeSet = true;
			setupPageFlipping();
		} else if (width == kVgaWidth && height == kModeXHeight) {
			_useVesa = false;
			setModeX(fromVesa);
		} else {
			warning("DOSGFX: no 256 color VESA mode of %dx%d", width, height);
			return false;
		}
	}

	_modeSet = true;
	logModeNotes();
	_physW = width;
	_physH = height;
	#ifdef USE_RGB_COLOR
	_physBpp = 1;
	#endif

	if (_useVesa)
		debug(1, "DOSGFX: VESA mode %dx%d, %s", width, height,
		        _vesa.isLinear() ? "linear framebuffer" : "banked access");
	else if (_modeX)
		debug(1, "DOSGFX: VGA Mode X, %dx%d", width, height);
	else
		debug(1, "DOSGFX: VGA mode 13h, %dx%d", width, height);

	// The frame that is sent to video memory has to hold the whole screen
	if ((size_t)_physW * _physH > _compositeSize) {
		delete[] _composite;
		_compositeSize = (size_t)_physW * _physH;
		_composite = new byte[_compositeSize];
	}

	// Whatever the overlay showed is gone
	createOverlay();

	// Reset the mouse driver only now that the mode is set: it adapts its
	// coordinate range to the mode.
	_hostMouseX = _physW / 2;
	_hostMouseY = _physH / 2;
	dosMouseInit(_physW, _physH);

	// A new mode starts with the BIOS default palette
	_dacKnown = false;
	_bigBlitTicks = 0; // the new mode may write at another speed
	if (_overlayVisible)
		writeOverlayDAC();
	else
		writeDAC(_palette, 0, 256);

	memset(_composite, 0, _physW * _physH);
	_lastCursorRect = Common::Rect();
	markAllDirty();
	_cursorDirty = true;
	return true;
}

// Mode 13h. Leaving a VESA mode, the VBE BIOS sets it (a GeForce under Windows 98 kept part of the VESA mode's
// state through the plain BIOS call); otherwise the plain BIOS call.
// dos_mode13=bios, vbe or text (mode 3 first) picks the way, for trying it on a card
void DOSGraphicsManager::setVgaMode13(bool fromVesa) {
	Common::String method(fromVesa ? "vbe" : "bios");
	if (ConfMan.hasKey("dos_mode13") && ConfMan.get("dos_mode13") != "auto")
		method = ConfMan.get("dos_mode13");

	__dpmi_regs r;
	if (method == "text") {
		memset(&r, 0, sizeof(r));
		r.x.ax = 0x0003; // BIOS: set video mode 3, 80x25 text
		__dpmi_int(0x10, &r);
	}

	bool viaVbe = false;
	if (method == "vbe") {
		memset(&r, 0, sizeof(r));
		r.x.ax = 0x4F02;
		r.x.bx = 0x0013;
		__dpmi_int(0x10, &r);
		viaVbe = r.x.ax == 0x004F;
	}
	if (!viaVbe) {
		memset(&r, 0, sizeof(r));
		r.x.ax = 0x0013; // BIOS: set video mode 13h, 320x200 256 colors
		__dpmi_int(0x10, &r);
	}

	// What the card holds now: the miscellaneous output, sequencer 1-4, graphics controller 5-6 and CRTC 00h-3Fh
	memset(&r, 0, sizeof(r));
	r.h.ah = 0x0F; // BIOS: get video mode
	__dpmi_int(0x10, &r);
	const int biosMode = r.h.al & 0x7F;

	Common::String registers = Common::String::format("misc %02X seq", inportb(0x3CC));
	for (int index = 1; index <= 4; index++) {
		outportb(0x3C4, index);
		registers += Common::String::format(" %02X", inportb(0x3C5));
	}
	registers += " gc";
	for (int index = 5; index <= 6; index++) {
		outportb(0x3CE, index);
		registers += Common::String::format(" %02X", inportb(0x3CF));
	}
	registers += " crtc";
	byte crtc[0x40];
	for (int index = 0; index < 0x40; index++) {
		outportb(0x3D4, index);
		crtc[index] = inportb(0x3D5);
		registers += Common::String::format(" %02X", crtc[index]);
	}

	_modeNotes.push_back(Common::String::format("DOSGFX: mode 13h set by %s%s, BIOS mode %02Xh, %s", viaVbe ? "VBE" : "the BIOS",
	                     method == "text" ? " after mode 3" : "", biosMode, registers.c_str()));
	const int startAddress = (crtc[0x0C] << 8) | crtc[0x0D];
	if (biosMode != 0x13 || crtc[0x13] != 0x28 || startAddress != 0)
		_modeWarnings.push_back(Common::String::format("DOSGFX: after setting mode 13h the BIOS reports mode %02Xh, line offset %02Xh, start %04Xh",
		                        biosMode, crtc[0x13], startAddress));
}

// Mode X: mode 13h with chain-4 off and 480-line timing, 320x240 in four planes of 80 bytes a line
void DOSGraphicsManager::setModeX(bool fromVesa) {
	setVgaMode13(fromVesa);
	_modeX = true;

	outportw(0x3C4, 0x0604); // sequencer memory mode: chain-4 off
	outportw(0x3C4, 0x0100); // synchronous reset
	outportb(0x3C2, 0xE3);   // miscellaneous output: 25 MHz clock, 480-line sync polarity
	outportw(0x3C4, 0x0300); // restart the sequencer

	outportb(0x3D4, 0x11);
	outportb(0x3D5, inportb(0x3D5) & 0x7F); // unprotect CRTC registers 0-7
	static const uint16 crtcTimings[] = {
		0x0D06, // vertical total
		0x3E07, // overflow
		0x4109, // cell height: 2 scan lines a pixel
		0xEA10, // vertical retrace start
		0xAC11, // vertical retrace end, registers protected again
		0xDF12, // vertical display end
		0x0014, // underline location: doubleword mode off
		0xE715, // vertical blank start
		0x0616, // vertical blank end
		0xE317  // mode control: byte mode
	};
	for (uint index = 0; index < ARRAYSIZE(crtcTimings); index++)
		outportw(0x3D4, crtcTimings[index]);

	// Mode 13h cleared only the bytes chain-4 used: clear all four planes
	static const byte zeroes[256] = { 0 };
	outportw(0x3C4, 0x0F02);
	for (uint32 offset = 0; offset < 0x10000; offset += sizeof(zeroes))
		dosmemput(zeroes, sizeof(zeroes), kVideoMemory + offset);
}

// If no mode is set yet, set the GUI's (dos_game_mode=640x480 starts in 640x480)
void DOSGraphicsManager::ensureVideoMode() {
	if (_modeSet)
		return;

	if (ConfMan.get("dos_game_mode") == "640x480" && setPhysicalMode(640, 480))
		return;

	if (isLauncherContext())
		setLauncherMode();
	else
		setPhysicalMode(kVgaWidth, kVgaHeight);
}

// No game is running (the launcher and its dialogs), as opposed to the
// menu a game shows over itself, which stays in the game's own mode.
bool DOSGraphicsManager::isLauncherContext() {
	return ConfMan.getActiveDomain() == nullptr;
}

// What choosing a mode found (chooseGuiMode(), listDirectModes()) is often decided before the mode is set,
// while the screen is still in text mode: logged once it is in a graphics mode, so that it goes to the log only.
// What went wrong is warned, the rest is a debug message
void DOSGraphicsManager::logModeNotes() {
	if (!_modeSet)
		return;
	for (uint note = 0; note < _modeWarnings.size(); note++)
		warning("%s", _modeWarnings[note].c_str());
	for (uint i = 0; i < _modeNotes.size(); i++)
		debug(1, "%s", _modeNotes[i].c_str());
	_modeWarnings.clear();
	_modeNotes.clear();
}

// The menus' resolution: the largest 256 color mode, up to a limit, that suits the monitor
//
//   dos_gui_mode  auto (default) | 320x200 | <width>x<height>
//   dos_gui_max   limit for auto, default 1024x768
//   dos_gui_edid  false stops asking the monitor for its size
//   SCUMMVM_DOS_EDID_SIZE=<width>x<height>   pretends the monitor reported that size
bool DOSGraphicsManager::chooseGuiMode(int &width, int &height) {
	if (_guiModeChosen) {
		width = _guiW;
		height = _guiH;
		return _guiModeValid;
	}
	_guiModeChosen = true;
	_guiModeValid = false;

	Common::String setting("auto");
	if (ConfMan.hasKey("dos_gui_mode"))
		setting = ConfMan.get("dos_gui_mode");
	setting.toLowercase();

	if (setting == "320x200" || setting == "vga" || setting == "off" || setting == "small") {
		_modeNotes.push_back(Common::String::format("DOSGFX: menus use VGA mode 13h (320x200) as configured"));
		return false;
	}

	int explicitW = 0, explicitH = 0;
	bool wantExplicit = setting != "auto" && dosParseSize(setting.c_str(), explicitW, explicitH);
	if (setting != "auto" && !wantExplicit)
		_modeWarnings.push_back(Common::String::format("DOSGFX: dos_gui_mode '%s' is not 'auto' or a size like 800x600; using auto", setting.c_str()));

	int maxW = 1024, maxH = 768;
	Common::String maxSetting;
	if (ConfMan.hasKey("dos_gui_max"))
		maxSetting = ConfMan.get("dos_gui_max");
	if (!maxSetting.empty() && !dosParseSize(maxSetting.c_str(), maxW, maxH)) {
		_modeWarnings.push_back(Common::String::format("DOSGFX: dos_gui_max '%s' is not a size like 1024x768; using 1024x768", maxSetting.c_str()));
		maxW = 1024;
		maxH = 768;
	}
	if (maxW > kGuiMaxWidth)
		maxW = kGuiMaxWidth;
	if (maxH > kGuiMaxHeight)
		maxH = kGuiMaxHeight;

	// What the monitor says it is, for the log (listFittingModes() leaves out the modes larger than that)
	int nativeW = 0, nativeH = 0;
	const char *monitorNote = nullptr;
	const bool haveNative = VesaDisplay::monitorSize(nativeW, nativeH, &monitorNote);
	if (*monitorNote)
		_modeNotes.push_back(Common::String::format("DOSGFX: %s", monitorNote));

	DosModeSize modes[64];
	int vbeVersion = 0;
	int count = listFittingModes(modes, 64, &vbeVersion);
	if (!count) {
		_modeWarnings.push_back(Common::String::format("DOSGFX: no 256 color VESA modes (VBE %d.%d); menus use VGA mode 13h",
		                     vbeVersion >> 8, vbeVersion & 0xFF));
		return false;
	}

	Common::String list;
	for (int i = 0; i < count && i < 40; i++)
		list += Common::String::format(" %dx%d", modes[i].w, modes[i].h);
	_modeNotes.push_back(Common::String::format("DOSGFX: VBE %d.%d, 256 color modes:%s", vbeVersion >> 8, vbeVersion & 0xFF, list.c_str()));
	_modeNotes.push_back(Common::String::format("DOSGFX: the card reports %d KB of video memory", VesaDisplay::videoMemoryKB()));

	// A size asked for by name, if the card has it
	if (wantExplicit) {
		for (int i = 0; i < count; i++) {
			if (modes[i].w == explicitW && modes[i].h == explicitH &&
			        explicitW <= kGuiMaxWidth && explicitH <= kGuiMaxHeight) {
				_guiW = explicitW;
				_guiH = explicitH;
				_guiModeValid = true;
				#ifdef USE_RGB_COLOR
				chooseGuiDepth();
				#endif
				_modeNotes.push_back(Common::String::format("DOSGFX: menus use %dx%d as configured", _guiW, _guiH));
				width = _guiW;
				height = _guiH;
				return true;
			}
		}
		_modeNotes.push_back(Common::String::format("DOSGFX: no %dx%d 256 color mode that the card and the monitor can show; choosing one", explicitW, explicitH));
	}

	DosModeSize best = { 0, 0 };
	if (!dosChooseGuiMode(modes, count, maxW, maxH, haveNative, nativeW, nativeH, best)) {
		_modeWarnings.push_back(Common::String::format("DOSGFX: no 256 color mode suits (limit %dx%d); menus use VGA mode 13h", maxW, maxH));
		return false;
	}

	_guiW = best.w;
	_guiH = best.h;
	_guiModeValid = true;
	#ifdef USE_RGB_COLOR
	chooseGuiDepth();
	#endif
	_modeNotes.push_back(Common::String::format("DOSGFX: menus use %dx%d (limit %dx%d)", _guiW, _guiH, maxW, maxH));
	width = _guiW;
	height = _guiH;
	return true;
}

bool DOSGraphicsManager::setLauncherMode() {
	int w, h;
	if (chooseGuiMode(w, h)) {
		#ifdef USE_RGB_COLOR
		// High color menus: the theme is drawn in its own colors instead of 256
		if (_guiBpp == 16) {
			for (int i = 0; i < _directCount; i++) {
				if (_direct[i].width == w && _direct[i].height == h && _direct[i].redPos == _guiRedPos) {
					if (setPhysicalDirect(_direct[i]))
						return true;
					break;
				}
			}
			_modeNotes.push_back(Common::String::format("DOSGFX: could not set the %dx%d high color menu mode; using 256 colors", w, h));
			_guiBpp = 8;
		}
		#endif
		if (setPhysicalMode(w, h))
			return true;

		_modeNotes.push_back(Common::String::format("DOSGFX: could not set the menu mode %dx%d; using 320x200", w, h));
		_guiModeValid = false; // do not try again
	}
	return setPhysicalMode(kVgaWidth, kVgaHeight);
}

int DOSGraphicsManager::listFittingModes(DosModeSize *modes, int maxCount, int *vbeVersion) {
	const int count = VesaDisplay::listModes(modes, maxCount, vbeVersion);
	int monitorW, monitorH;
	const bool haveMonitor = VesaDisplay::monitorSize(monitorW, monitorH);
	const long memory = (long)VesaDisplay::videoMemoryKB() * 1024;

	Common::String refused;
	int kept = 0;
	for (int i = 0; i < count; i++) {
		if (dosModeFits(modes[i].w, modes[i].h, 0, 1, haveMonitor, monitorW, monitorH, memory))
			modes[kept++] = modes[i];
		else
			refused += Common::String::format(" %dx%d", modes[i].w, modes[i].h);
	}
	if (!_fittingNoted) {
		_fittingNoted = true;
		noteRefusedModes(refused, haveMonitor, monitorW, monitorH, memory);
	}
	return kept;
}

void DOSGraphicsManager::noteRefusedModes(const Common::String &refused, bool haveMonitor, int monitorW, int monitorH, long videoMemory) {
	if (refused.empty())
		return;
	const Common::String monitor = haveMonitor ? Common::String::format("%dx%d", monitorW, monitorH) : Common::String("unknown");
	const long memoryKB = videoMemory / 1024;
	_modeNotes.push_back(Common::String::format("DOSGFX: modes too large for the monitor (%s) or the video memory (%ld KB):%s", monitor.c_str(), memoryKB, refused.c_str()));
}

void DOSGraphicsManager::restoreTextMode() {
	if (!_modeSet)
		return;

	_vesa.release();
	_useVesa = false;
	_modeX = false;
	_flipping = false;

	__dpmi_regs r;
	memset(&r, 0, sizeof(r));
	r.x.ax = 0x0003; // BIOS: set video mode 3, 80x25 text
	__dpmi_int(0x10, &r);
	_modeSet = false;
}

void DOSGraphicsManager::writeDAC(const byte *rgb8, uint start, uint num) {
	outportb(0x3C8, start);
	for (uint i = 0; i < num * 3; i++)
		outportb(0x3C9, rgb8[start * 3 + i] >> 2); // DAC takes 6 bits
}

// Fixed 3-3-2 palette used while the overlay is visible
void DOSGraphicsManager::writeOverlayDAC() {
	outportb(0x3C8, 0);
	for (int i = 0; i < 256; i++) {
		uint8 r, g, b;
		dosPalette332(i, r, g, b);
		outportb(0x3C9, r);
		outportb(0x3C9, g);
		outportb(0x3C9, b);
	}
}

// Features

bool DOSGraphicsManager::hasFeature(OSystem::Feature f) const {
	if (f == OSystem::kFeatureNoTrueColor) {
		// Without a direct color mode, high color is only dithered: no true color options
		#ifdef USE_RGB_COLOR
		const_cast<DOSGraphicsManager *>(this)->listDirectModes();
		return _directCount == 0;
		#else
		return true;
		#endif
	}
	return f == OSystem::kFeatureCursorPalette;
}

void DOSGraphicsManager::setFeatureState(OSystem::Feature f, bool enable) {
	if (f == OSystem::kFeatureCursorPalette) {
		_cursorPaletteEnabled = enable;
		_cursorMapDirty = true;
		_cursorDirty = true;
	}
}

bool DOSGraphicsManager::getFeatureState(OSystem::Feature f) const {
	return f == OSystem::kFeatureCursorPalette && _cursorPaletteEnabled;
}

#ifdef USE_RGB_COLOR
Graphics::PixelFormat DOSGraphicsManager::getScreenFormat() const {
	if (_screen.getPixels())
		return _screen.format;
	return Graphics::PixelFormat::createFormatCLUT8();
}

// The formats the card can show, best first: its true color ones (32-bit ahead of
// 24-bit), its high color ones (RGB565 ahead of RGB555), then 256 colors, which
// every card has.
Common::List<Graphics::PixelFormat> DOSGraphicsManager::getSupportedFormats() const {
	const_cast<DOSGraphicsManager *>(this)->listDirectModes();

	Common::List<Graphics::PixelFormat> list;
	for (int pass = 0; pass < 4; pass++) {
		for (int i = 0; i < _directCount; i++) {
			const int bytesPerPixel = dosVesaBytesPerPixel(_direct[i].bpp);
			const bool wanted[] = {
				bytesPerPixel == 4,
				bytesPerPixel == 3,
				bytesPerPixel == 2 && _direct[i].greenSize == 6,
				bytesPerPixel == 2 && _direct[i].greenSize != 6
			};
			if (!wanted[pass])
				continue;

			Graphics::PixelFormat f = modeFormat(_direct[i]);
			bool seen = false;
			for (const auto &g : list) {
				if (g == f)
					seen = true;
			}
			if (!seen)
				list.push_back(f);
		}
	}

	list.push_back(Graphics::PixelFormat::createFormatCLUT8());

	// Formats the card cannot show are dithered, and come last so engines prefer the others
	if (ditherAllowed()) {
		static const Graphics::PixelFormat shown[] = {
			Graphics::PixelFormat(2, 5, 6, 5, 0, 11, 5, 0, 0), // RGB565
			Graphics::PixelFormat(2, 5, 5, 5, 0, 10, 5, 0, 0)  // RGB555
		};
		for (const auto &f : shown) {
			bool seen = false;
			for (const auto &g : list) {
				if (g == f)
					seen = true;
			}
			if (!seen)
				list.push_back(f);
		}
	}
	return list;
}
#endif

// Screen size / transactions

void DOSGraphicsManager::initSize(uint width, uint height, const Graphics::PixelFormat *format) {
	_pending = true;
	_pendingW = width;
	_pendingH = height;
	#ifdef USE_RGB_COLOR
	// 256 colors is always possible; a high color format only if the card
	// has a mode laid out that way, a true color one if it has any direct color mode
	_pendingFormat = format ? *format : Graphics::PixelFormat::createFormatCLUT8();
	_pendingFormatOk = true;
	if (format && format->bytesPerPixel != 1) {
		listDirectModes();
		_pendingFormatOk = false;
		for (int i = 0; i < _directCount; i++) {
			const Graphics::PixelFormat shown = modeFormat(_direct[i]);
			if (shown == *format || format->bytesPerPixel >= 3)
				_pendingFormatOk = true;
		}

		// Or a 16-bit format that can be shown dithered in 256 colors
		if (!_pendingFormatOk && ditherAllowed() && format->bytesPerPixel == 2 &&
		        format->rBits() >= 5 && format->gBits() >= 5 && format->bBits() >= 5)
			_pendingFormatOk = true;
	}
	#else
	_pendingFormatOk = !format || format->bytesPerPixel == 1;
	#endif
}

void DOSGraphicsManager::beginGFXTransaction() {
	_pending = false;
	_pendingFormatOk = true;
}

OSystem::TransactionError DOSGraphicsManager::endGFXTransaction() {
	const OSystem::TransactionError result = endTransaction();
	// The screen is in a graphics mode now: what start-up found goes to the log, not the text screen
	if (_modeSet && !_startupLogged) {
		_startupLogged = true;
		dosLogStartup();
	}
	return result;
}

OSystem::TransactionError DOSGraphicsManager::endTransaction() {
	if (!_pending)
		return OSystem::kTransactionSuccess;
	_pending = false;

	if (!_pendingFormatOk)
		return OSystem::kTransactionFormatNotSupported;

	#ifdef USE_RGB_COLOR
	if (_pendingFormat.bytesPerPixel > 1)
		return endDeepTransaction();
	_dither = false; // an ordinary 256 color game: the game's own palette
	#endif

	if (_pendingW == 0 || _pendingH == 0 || _pendingW > kGuiMaxWidth || _pendingH > kGuiMaxHeight)
		return OSystem::kTransactionSizeChangeFailed;

	// 320x200 or smaller fits VGA mode 13h, 320x240 a VESA mode of that size or Mode X; anything up to
	// 640x480 (the SCUMM v7 and v8 games) needs a VESA mode
	bool small = _pendingW <= (uint)kVgaWidth && _pendingH <= (uint)kVgaHeight;
	const bool fitsModeX = _pendingW <= (uint)kVgaWidth && _pendingH <= (uint)kModeXHeight;

	// dos_game_mode=640x480 uses the 640x480 mode even for small games, which
	// are then centerd in it: for a card whose mode 13h does not work, and for
	// trying that mode without a v7 or v8 game
	const bool forced640 = ConfMan.get("dos_game_mode") == "640x480";
	if (forced640)
		small = false;

	// Larger still (SCUMM's Hercules mode is 720x350): the smallest VESA mode the card has that holds it
	int physW = small ? kVgaWidth : kMaxWidth;
	int physH = small ? kVgaHeight : kMaxHeight;
	if (!small && fitsModeX && !forced640) {
		physW = kVgaWidth;
		physH = kModeXHeight;
	}
	if (_pendingW > kMaxWidth || _pendingH > kMaxHeight) {
		DosModeSize modes[64];
		DosModeSize best = { 0, 0 };
		int count = listFittingModes(modes, 64);
		if (!dosChooseGameMode(modes, count, _pendingW, _pendingH, kGuiMaxWidth, kGuiMaxHeight, best)) {
			warning("DOSGFX: no 256 color VESA mode holds a %ux%u screen", _pendingW, _pendingH);
			return OSystem::kTransactionSizeChangeFailed;
		}
		physW = best.w;
		physH = best.h;
	}

	// The launcher asks for 320x200 too, but gets the GUI mode (see chooseGuiMode())
	bool modeOk;
	if (small && isLauncherContext())
		modeOk = setLauncherMode();
	else
		modeOk = setPhysicalMode(physW, physH);
	if (!modeOk)
		return OSystem::kTransactionSizeChangeFailed;

	_screen.free();
	_screen.create(_pendingW, _pendingH, Graphics::PixelFormat::createFormatCLUT8());
	memset(_screen.getPixels(), 0, _screen.pitch * _screen.h);

	_gameScale = 1;
	_offX = (_physW - (int)_pendingW) / 2;
	_offY = (_physH - (int)_pendingH) / 2;

	// The mode is the new game's: hideOverlay() must not put a 320x200 one back
	_overlayRaised = false;
	_raiseOverlay = overlayRaisesMode();
	if (_overlay.w != getOverlayWidth() || _overlay.h != getOverlayHeight())
		createOverlay();

	markAllDirty();
	_cursorDirty = true;

	_screenChangeID++;
	return OSystem::kTransactionSuccess;
}

int16 DOSGraphicsManager::getHeight() const {
	return _screen.h;
}

int16 DOSGraphicsManager::getWidth() const {
	return _screen.w;
}

// Palette

void DOSGraphicsManager::setPalette(const byte *colors, uint start, uint num) {
	if (start >= 256)
		return;
	if (start + num > 256)
		num = 256 - start;

	memcpy(_palette + start * 3, colors, num * 3);
	_cursorMapDirty = true;

	// The DAC takes care of the screen; only a cursor whose colors depend
	// on this palette has to be redrawn.
	if (_cursorPaletteEnabled || _overlayVisible)
		_cursorDirty = true;

	// Written in updateScreen(), after the new pixels: the DAC would otherwise
	// show the previous picture in the new colors
	if (_modeSet && !_overlayVisible)
		_palettePending = true;
}

void DOSGraphicsManager::grabPalette(byte *colors, uint start, uint num) const {
	if (start >= 256)
		return;
	if (start + num > 256)
		num = 256 - start;

	memcpy(colors, _palette + start * 3, num * 3);
}

// Dirty rectangles

void DOSGraphicsManager::addDirty(const Common::Rect &rect) {
	if (_dirtyAll)
		return;

	Common::Rect r = rect;
	r.clip(_physW, _physH);
	if (r.isEmpty())
		return;

	// Already covered, or covers one we have
	for (int i = 0; i < _dirtyCount; i++) {
		if (_dirty[i].contains(r))
			return;
		if (r.contains(_dirty[i])) {
			_dirty[i] = r;
			return;
		}
	}

	if (_dirtyCount == kMaxDirty) {
		// Too many: replace them all by their bounding box
		for (int i = 1; i < _dirtyCount; i++)
			_dirty[0].extend(_dirty[i]);
		_dirty[0].extend(r);
		_dirtyCount = 1;
		return;
	}

	_dirty[_dirtyCount++] = r;
}

Common::Rect DOSGraphicsManager::cursorRect() const {
	if (!_cursorVisible || !_cursor)
		return Common::Rect();

	int x = _hostMouseX - _hotX;
	int y = _hostMouseY - _hotY;
	Common::Rect r(x, y, x + (int)_cursorW, y + (int)_cursorH);
	r.clip(_physW, _physH);
	if (r.isEmpty())
		return Common::Rect();
	return r;
}

// Drawing

void DOSGraphicsManager::copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) {
	clearBanner();
	if (!_screen.getPixels())
		return;
	_screen.copyRectToSurface(buf, pitch, x, y, w, h);

	if (!_overlayVisible)
		addDirty(Common::Rect(x * _gameScale + gameLeft(), y * _gameScale + gameTop(),
		                      (x + w) * _gameScale + gameLeft(), (y + h) * _gameScale + gameTop()));
}

Graphics::Surface *DOSGraphicsManager::lockScreen() {
	return &_screen;
}

void DOSGraphicsManager::unlockScreen() {
	clearBanner();
	// The caller may have drawn anywhere
	if (!_overlayVisible)
		markAllDirty();
}

void DOSGraphicsManager::setShakePos(int shakeXOffset, int shakeYOffset) {
	if (_shakeX == shakeXOffset && _shakeY == shakeYOffset)
		return;
	_shakeX = shakeXOffset;
	_shakeY = shakeYOffset;
	if (!_overlayVisible)
		markAllDirty();
}

int DOSGraphicsManager::gameLeft() const {
	return _offX + _shakeX * _gameScale;
}

int DOSGraphicsManager::gameTop() const {
	return _offY + _shakeY * _gameScale;
}

void DOSGraphicsManager::fillScreen(uint32 col) {
	clearBanner();
	if (!_screen.getPixels())
		return;
	_screen.fillRect(Common::Rect(0, 0, _screen.w, _screen.h), col);

	if (!_overlayVisible)
		markAllDirty();
}

void DOSGraphicsManager::fillScreen(const Common::Rect &r, uint32 col) {
	clearBanner();
	if (!_screen.getPixels())
		return;
	_screen.fillRect(r, col);

	if (!_overlayVisible) {
		Common::Rect d(r.left * _gameScale, r.top * _gameScale, r.right * _gameScale, r.bottom * _gameScale);
		d.translate(gameLeft(), gameTop());
		addDirty(d);
	}
}

/** Render the game screen, or the overlay, for the pixels in r. */
void DOSGraphicsManager::renderRect(byte *dst, const Common::Rect &r) {
	#ifdef USE_RGB_COLOR
	if (_physBpp > 1) {
		renderRectDirect(dst, r);
		return;
	}
	if (_dither && !_overlayVisible) {
		renderRectDither(dst, r);
		return;
	}
	#endif

	if (_overlayVisible) {
		for (int y = r.top; y < r.bottom; y++) {
			const uint16 *src = (const uint16 *)_overlay.getBasePtr(0, y);
			byte *d = dst + y * _physW;
			for (int x = r.left; x < r.right; x++) {
				uint16 p = src[x];
				byte r3 = (p >> 11) >> 2;         // 5 bits -> top 3
				byte g3 = ((p >> 5) & 0x3F) >> 3; // 6 bits -> top 3
				byte b2 = (p & 0x1F) >> 3;        // 5 bits -> top 2
				d[x] = (r3 << 5) | (g3 << 2) | b2;
			}
		}
		return;
	}

	for (int y = r.top; y < r.bottom; y++) {
		byte *d = dst + y * _physW;
		int gy = y - gameTop();

		// Outside the game screen (when it is smaller than 320x200): black
		if (!_screen.getPixels() || gy < 0 || gy >= _screen.h) {
			memset(d + r.left, 0, r.width());
			continue;
		}

		int gx0 = MAX<int>(r.left, gameLeft());
		int gx1 = MIN<int>(r.right, gameLeft() + _screen.w);
		if (gx0 >= gx1) {
			memset(d + r.left, 0, r.width());
			continue;
		}

		if (gx0 > r.left)
			memset(d + r.left, 0, gx0 - r.left);
		memcpy(d + gx0, _screen.getBasePtr(gx0 - gameLeft(), gy), gx1 - gx0);
		if (gx1 < r.right)
			memset(d + gx1, 0, r.right - gx1);
	}
}

void DOSGraphicsManager::rebuildCursorMap() {
	_cursorMapDirty = false;

	if (_overlayVisible) {
		// Everything on screen is 3-3-2 now
		const byte *pal = _cursorPaletteEnabled ? _cursorPalette : _palette;
		for (int i = 0; i < 256; i++)
			_cursorMap[i] = dosRgbTo332(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]);
	}
	#ifdef USE_RGB_COLOR
	else if (_dither) {
		// A high color game on a 256 color screen: the color cube
		const byte *pal = _cursorPaletteEnabled ? _cursorPalette : _palette;
		for (int i = 0; i < 256; i++)
			_cursorMap[i] = _plainR[pal[i * 3]] + _plainG[pal[i * 3 + 1]] + _plainB[pal[i * 3 + 2]];
	}
	#endif
	else if (_cursorPaletteEnabled) {
		// The cursor has its own colors; find the closest ones in the
		// game palette, since VGA has one palette for everything.
		for (int i = 0; i < 256; i++) {
			int best = 0;
			int bestDist = 0x7FFFFFFF;
			for (int j = 0; j < 256; j++) {
				int dr = _cursorPalette[i * 3] - _palette[j * 3];
				int dg = _cursorPalette[i * 3 + 1] - _palette[j * 3 + 1];
				int db = _cursorPalette[i * 3 + 2] - _palette[j * 3 + 2];
				int dist = dr * dr + dg * dg + db * db;
				if (dist < bestDist) {
					bestDist = dist;
					best = j;
					if (!dist)
						break;
				}
			}
			_cursorMap[i] = best;
		}
	} else {
		for (int i = 0; i < 256; i++)
			_cursorMap[i] = i;
	}
}

/** Draw the cursor into dst, but only the part inside clip. */
void DOSGraphicsManager::drawCursor(byte *dst, const Common::Rect &clip) {
	if (!_cursorVisible || !_cursor)
		return;

	#ifdef USE_RGB_COLOR
	if (_physBpp > 1) {
		drawCursorDirect(dst, clip);
		return;
	}
	if (_cursorBpp != 1) {
		// A high color cursor: only a high color game on a 256 color screen has one
		if (_dither && !_overlayVisible)
			drawCursorDithered(dst, clip);
		return;
	}
	#endif

	if (_cursorMapDirty)
		rebuildCursorMap();

	int ox = _hostMouseX - _hotX;
	int oy = _hostMouseY - _hotY;

	int y0 = MAX<int>(clip.top, oy);
	int y1 = MIN<int>(clip.bottom, oy + (int)_cursorH);
	int x0 = MAX<int>(clip.left, ox);
	int x1 = MIN<int>(clip.right, ox + (int)_cursorW);

	for (int y = y0; y < y1; y++) {
		const byte *src = _cursor + (y - oy) * _cursorW + (x0 - ox);
		byte *d = dst + y * _physW;
		for (int x = x0; x < x1; x++, src++) {
			byte c = *src;
			if ((uint32)c == _keycolor)
				continue;
			d[x] = _cursorMap[c];
		}
	}
}

/** Copy the part of _composite inside r to video memory. */
void DOSGraphicsManager::blitRect(const Common::Rect &r) {
	#ifdef USE_RGB_COLOR
	if (_physBpp > 1) {
		// Direct color: the same byte-wise writer, with the rectangle in bytes
		_vesa.putRect(_composite + ((size_t)r.top * _physW + r.left) * _physBpp, _physW * _physBpp,
		              r.left * _physBpp, r.top, r.width() * _physBpp, r.height());
		return;
	}
	#endif

	if (_useVesa) {
		_vesa.putRect(_composite + r.top * _physW + r.left, _physW,
		              r.left, r.top, r.width(), r.height());
		return;
	}

	if (_modeX) {
		blitModeX(r);
		return;
	}

	if (r.left == 0 && r.right == _physW) {
		// Whole rows are contiguous: one copy
		dosmemput(_composite + r.top * _physW, r.height() * _physW,
		          kVideoMemory + r.top * _physW);
		return;
	}

	for (int y = r.top; y < r.bottom; y++) {
		dosmemput(_composite + y * _physW + r.left, r.width(),
		          kVideoMemory + y * _physW + r.left);
	}
}

// Mode X: pixel x is in plane x % 4 at byte x / 4; each plane's pixels of a line go in one copy
void DOSGraphicsManager::blitModeX(const Common::Rect &r) {
	const int planeLineBytes = _physW / 4;
	byte planeRow[kVgaWidth / 4];
	for (int plane = 0; plane < 4; plane++) {
		const int firstX = r.left + ((plane - r.left) & 3);
		if (firstX >= r.right)
			continue;
		const int count = (r.right - firstX + 3) / 4;
		outportw(0x3C4, (0x100 << plane) | 0x02); // map mask: this plane
		for (int y = r.top; y < r.bottom; y++) {
			const byte *src = _composite + y * _physW + firstX;
			for (int index = 0; index < count; index++)
				planeRow[index] = src[index * 4];
			dosmemput(planeRow, count, kVideoMemory + y * planeLineBytes + firstX / 4);
		}
	}
}

// Mode X video memory, read back into a linear picture
void DOSGraphicsManager::readModeX(byte *dst) {
	const int planeLineBytes = _physW / 4;
	byte planeRow[kVgaWidth / 4];
	for (int plane = 0; plane < 4; plane++) {
		outportw(0x3CE, (plane << 8) | 0x04); // read map select
		for (int y = 0; y < _physH; y++) {
			dosmemget(kVideoMemory + y * planeLineBytes, planeLineBytes, planeRow);
			for (int index = 0; index < planeLineBytes; index++)
				dst[y * _physW + index * 4 + plane] = planeRow[index];
		}
	}
}

// Redraw everything from scratch and compare with what is in video memory.
void DOSGraphicsManager::verifyFrame() {
	#ifdef USE_RGB_COLOR
	if (_physBpp > 1) {
		verifyFrameDirect();
		return;
	}
	#endif

	const Common::Rect full(0, 0, _physW, _physH);

	renderRect(_verifyBuf, full);
	drawCursor(_verifyBuf, full);
	drawBanner(_verifyBuf, full);
	if (_useVesa)
		_vesa.readAll(_vramBuf);
	else if (_modeX)
		readModeX(_vramBuf);
	else
		dosmemget(kVideoMemory, _physW * _physH, _vramBuf);

	_verifyFrames++;

	if (memcmp(_verifyBuf, _vramBuf, (_physW * _physH)) != 0) {
		_verifyBad++;
		if (_verifyBad <= 5) {
			int i = 0;
			int count = 0;
			for (int p = 0; p < (_physW * _physH); p++) {
				if (_verifyBuf[p] != _vramBuf[p]) {
					if (!count)
						i = p;
					count++;
				}
			}
			warning("DOSGFX verify: frame %u differs in %d pixels, first at x=%d y=%d (expected %u, video memory has %u)",
			        _verifyFrames, count, i % _physW, i / _physW, _verifyBuf[i], _vramBuf[i]);
		}
	}

	if (_verifyFrames == 20 || _verifyFrames == 200 || _verifyFrames == 1000 || _verifyFrames % 5000 == 0)
		warning("DOSGFX verify: %u frames checked, %u differed (%dx%d%s%s)", _verifyFrames, _verifyBad,
		        _physW, _physH, _useVesa ? (_vesa.isLinear() ? ", VESA linear" : ", VESA banked") : (_modeX ? ", Mode X" : ", VGA"),
		        _overlayVisible ? ", overlay" : "");
}

// A line of text for the person at the screen, drawn by the program itself: the
// BIOS would draw it at 8x8 pixels. The BIOS font is read from the card.
bool DOSGraphicsManager::loadRomFont() {
	if (_romFontLoaded)
		return true;

	__dpmi_regs r;
	memset(&r, 0, sizeof(r));
	r.x.ax = 0x1130; // get font information
	r.h.bh = 3;      // the ROM 8x8 font
	__dpmi_int(0x10, &r);
	unsigned long address = ((unsigned long)r.x.es << 4) + r.x.bp;
	if (!address)
		return false;

	dosmemget(address, sizeof(_romFont), _romFont);
	_romFontLoaded = true;
	return true;
}

Common::Rect DOSGraphicsManager::bannerRect() const {
	if (_banner.empty())
		return Common::Rect();

	int lines = 0, widest = 0, run = 0;
	for (uint i = 0; i < _banner.size(); i++) {
		if (_banner[i] == '\n') {
			lines++;
			widest = MAX(widest, run);
			run = 0;
		} else {
			run++;
		}
	}
	const DosBannerLayout &l = _bannerLayout;
	return Common::Rect(l.margin, l.margin, l.margin + widest * l.glyph, l.margin + lines * l.lineStep);
}

void DOSGraphicsManager::showBanner(const char *text) {
	if (!_modeSet || !loadRomFont())
		return;

	const DosBannerLayout layout = dosBannerLayout(_physW, _physH);
	Common::String wrapped;
	if (!dosBannerWrap(text, layout.perLine, layout.maxLines, wrapped))
		return;

	clearBanner();
	_banner = wrapped;
	_bannerLayout = layout;
	// Before a game starts, the banner goes on a blank screen
	_bannerBlank = g_engine == nullptr;
	if (_bannerBlank)
		markAllDirty();
	else
		addDirty(bannerRect());

	// 256 colors: a palette entry of its own, put back with the next palette
	// write. Written after the update, which brings the game's palette.
	updateScreen();
	#ifdef USE_RGB_COLOR
	if (_physBpp == 1)
	#endif
	{
		outportb(0x3C8, 255);
		outportb(0x3C9, 0);
		outportb(0x3C9, 63);
		outportb(0x3C9, 0);
		_palettePending = true;
		_dacKnown = false;
	}
}

void DOSGraphicsManager::clearBanner() {
	if (_banner.empty())
		return;
	const Common::Rect r = bannerRect();
	_banner.clear();
	if (_modeSet) {
		if (_bannerBlank)
			markAllDirty();
		else
			addDirty(r);
	}
	_bannerBlank = false;
}

/** Draw the banner into dst, but only the part inside clip. */
void DOSGraphicsManager::drawBanner(byte *dst, const Common::Rect &clip) {
	if (_banner.empty() || !_romFontLoaded)
		return;

	int bpp = 1;
	uint32 color = 255;
	#ifdef USE_RGB_COLOR
	if (_physBpp > 1) {
		bpp = _physBpp;
		color = _physFormat.RGBToColor(0, 255, 0);
	}
	#endif

	if (_bannerBlank) {
		for (int y = clip.top; y < clip.bottom; y++)
			memset(dst + ((size_t)y * _physW + clip.left) * bpp, 0, (size_t)clip.width() * bpp);
	}

	const DosBannerLayout &l = _bannerLayout;
	int y0 = l.margin;
	int x0 = l.margin;
	int x = x0;
	int y = y0;
	for (uint i = 0; i < _banner.size(); i++) {
		const char c = _banner[i];
		if (c == '\n') {
			x = x0;
			y += l.lineStep;
			continue;
		}

		const uint8 *glyph = _romFont + (uint8)c * 8;
		for (int row = 0; row < 8; row++) {
			for (int col = 0; col < 8; col++) {
				if (!(glyph[row] & (0x80 >> col)))
					continue;
				for (int dy = 0; dy < l.scale; dy++) {
					const int py = y + row * l.scale + dy;
					if (py < clip.top || py >= clip.bottom)
						continue;
					for (int dx = 0; dx < l.scale; dx++) {
						const int px = x + col * l.scale + dx;
						if (px < clip.left || px >= clip.right)
							continue;
						dosWritePixel(dst + ((size_t)py * _physW + px) * bpp, bpp, color);
					}
				}
			}
		}
		x += l.glyph;
	}
}

// Page flipping: draw the next picture to a page that is not on the display, then
// show it. dos_pageflip=false leaves it off.
bool DOSGraphicsManager::pageFlipWanted() const {
	bool wanted = true;
	if (ConfMan.hasKey("dos_pageflip"))
		wanted = ConfMan.getBool("dos_pageflip");
	return wanted;
}

// After a VESA mode is set
void DOSGraphicsManager::setupPageFlipping() {
	_flipping = false;
	_prevBox = Common::Rect();
	const int pages = _vesa.setupPages();
	if (pages >= 2) {
		_flipping = true;
		debug(1, "DOSGFX: %d display pages: drawing to a hidden page, switching at the vertical retrace", pages);
	} else if (pageFlipWanted()) {
		debug(1, "DOSGFX: no page flipping in this mode (too little video memory, or the card cannot switch pages)");
	}
}

// Wait for the start of the next vertical retrace. The loops are bounded: a
// display adapter that never reports it must not hang the program.
void DOSGraphicsManager::waitRetrace() {
	unsigned n = 0;
	while ((inportb(0x3DA) & 8) && ++n < 400000) {
	}
	n = 0;
	while (!(inportb(0x3DA) & 8) && ++n < 800000) {
	}
}

// Write the palette the screen is meant to have now
void DOSGraphicsManager::applyPalette() {
	_palettePending = false;
	if (_overlayVisible)
		writeOverlayDAC();
	#ifdef USE_RGB_COLOR
	else if (_dither) {
		writeDitherDAC();
		_dacKnown = false;
	}
	#endif
	else {
		writeDAC(_palette, 0, 256);
		_dacKnown = true;
	}
}

// The picture goes straight to the display (VGA mode 13h, or a mode with room
// for one page only)
void DOSGraphicsManager::presentDirect(bool big, bool blank) {
	// A fast card gets the new palette at the retrace, then the pixels, ahead of the beam;
	// a slow one gets it after the pixels, so the old picture never shows in new colors
	const uint64 fastBlit = UCLOCKS_PER_SEC / 80; // 12.5 ms, a frame at 60 Hz is 16.7
	bool paletteFirst = _palettePending && !blank && !_overlayVisible && _bigBlitTicks != 0 &&
	                    _bigBlitTicks < fastBlit;
	#ifdef USE_RGB_COLOR
	if (_dither)
		paletteFirst = false;
	#endif
	if (big || paletteFirst)
		waitRetrace();
	if (paletteFirst) {
		_palettePending = false;
		writeDAC(_palette, 0, 256);
		_dacKnown = true;
	}

	const uint64 blitStart = big ? (uint64)uclock() : 0;
	if (_dirtyAll) {
		const Common::Rect full(0, 0, _physW, _physH);
		renderRect(_composite, full);
		drawCursor(_composite, full);
		drawBanner(_composite, full);
		blitRect(full);
	} else {
		for (int i = 0; i < _dirtyCount; i++) {
			renderRect(_composite, _dirty[i]);
			drawCursor(_composite, _dirty[i]);
			drawBanner(_composite, _dirty[i]);
			blitRect(_dirty[i]);
		}
	}
	if (big)
		_bigBlitTicks = MAX<uint64>((uint64)uclock() - blitStart, 1);
	_dirtyAll = false;
	_dirtyCount = 0;

	if (_palettePending)
		applyPalette();
}

// Page flipping: draw to the hidden page, then show it with the new palette at the retrace
void DOSGraphicsManager::presentFlipped() {
	if (!_dirtyAll && _dirtyCount == 0) {
		// Nothing to draw: a palette change alone (a fade, color cycling)
		if (_palettePending) {
			waitRetrace();
			applyPalette();
		}
		return;
	}

	const Common::Rect full(0, 0, _physW, _physH);
	Common::Rect box;

	if (_dirtyAll) {
		renderRect(_composite, full);
		drawCursor(_composite, full);
		drawBanner(_composite, full);
		box = full;
	} else {
		for (int i = 0; i < _dirtyCount; i++) {
			renderRect(_composite, _dirty[i]);
			drawCursor(_composite, _dirty[i]);
			drawBanner(_composite, _dirty[i]);
			if (box.isEmpty())
				box = _dirty[i];
			else
				box.extend(_dirty[i]);
		}
	}

	// The page to draw to was on the display until the last flip took effect
	if ((uint64)uclock() - _lastFlip < UCLOCKS_PER_SEC / 50)
		waitRetrace();

	// This update's changes, and what the last one changed on the other page
	if (_dirtyAll) {
		blitRect(full);
	} else {
		for (int i = 0; i < _dirtyCount; i++)
			blitRect(_dirty[i]);
		if (!_prevBox.isEmpty())
			blitRect(_prevBox);
	}

	_dirtyAll = false;
	_dirtyCount = 0;

	const bool flipped = _vesa.flip();

	if (!flipped) {
		// The card gave up page flipping: one page, and all of it drawn again
		_flipping = false;
		_prevBox = Common::Rect();
		markAllDirty();
		warning("DOSGFX: the card did not switch display pages; page flipping is off");
		return;
	}
	_lastFlip = (uint64)uclock();
	_prevBox = box;

	if (_palettePending)
		applyPalette();
}

void DOSGraphicsManager::updateScreen() {
	if (!_modeSet)
		return;

	if (_verify) {
		// Jump the cursor around so erasing and redrawing it is exercised
		unsigned n = _verifyFrames + 1;
		_hostMouseX = 10 + (n * 37) % 300;
		_hostMouseY = 10 + (n * 23) % 180;
		if (_cursor)
			_cursorVisible = true;
	}

	// The game screen's scale changes with the mode and when the overlay is shown
	updateCursorScale();

	// The cursor moved or changed: redraw where it was and where it is
	Common::Rect cur = cursorRect();
	if (_cursorDirty || !(cur == _lastCursorRect)) {
		addDirty(_lastCursorRect);
		addDirty(cur);
		_cursorDirty = false;
	}
	_lastCursorRect = cur;

	// How much of the screen this update redraws
	long area = _dirtyAll ? (long)_physW * _physH : 0;
	for (int i = 0; !_dirtyAll && i < _dirtyCount; i++)
		area += (long)_dirty[i].width() * _dirty[i].height();
	const bool big = area >= (long)_physW * _physH / 2;

	#ifdef USE_RGB_COLOR
	// A direct color mode has no palette to write
	if (_physBpp > 1)
		_palettePending = false;
	#endif

	// After an overlay or mode switch the screen holds the other picture's
	// pixels: show black until the new ones are drawn, then the new colors.
	const bool blank = _palettePending && !_dacKnown;
	if (blank) {
		static const byte black[256 * 3] = { 0 };
		writeDAC(black, 0, 256);
	}

	if (_flipping) {
		presentFlipped();
	} else {
		presentDirect(big, blank);
	}

	if (_verify)
		verifyFrame();

	if (_shotInterval && (uint64)uclock() >= _shotNext) {
		saveTestScreenshot();
		_shotNext = (uint64)uclock() + _shotInterval;
	}
}

// A PNG where ScummVM can write one, a BMP otherwise, as the SDL backends write their screenshots
#ifdef USE_PNG
static bool writeScreenshot(Common::WriteStream &out, const Graphics::Surface &data, const byte *palette) {
	return Image::writePNG(out, data, palette);
}
#else
static bool writeScreenshot(Common::WriteStream &out, const Graphics::Surface &data, const byte *palette) {
	return Image::writeBMP(out, data, palette);
}
#endif

// The custom backend action events of getKeymap()
enum DosGraphicsAction {
	kDosActionSaveScreenshot = 100
};

Common::Keymap *DOSGraphicsManager::getKeymap() {
	using namespace Common;

	Keymap *keymap = new Keymap(Keymap::kKeymapTypeGlobal, "dos-graphics", _("Graphics"));

	Action *action = new Action("SCRS", _("Save screenshot"));
	action->addDefaultInputMapping("A+s");
	action->setCustomBackendActionEvent(kDosActionSaveScreenshot);
	keymap->addAction(action);

	return keymap;
}

bool DOSGraphicsManager::notifyEvent(const Common::Event &event) {
	if (event.type != Common::EVENT_CUSTOM_BACKEND_ACTION_START)
		return false;

	switch ((DosGraphicsAction)event.customType) {
	case kDosActionSaveScreenshot:
		saveScreenshot();
		return true;

	default:
		return false;
	}
}

void DOSGraphicsManager::saveScreenshot() {
	if (!_modeSet)
		return;

	const Common::Path screenshotsPath = ConfMan.getPath("screenshotpath");
	const Common::String currentTarget = ConfMan.getActiveDomainName();
	#ifdef USE_PNG
	const char *extension = "png";
	#else
	const char *extension = "bmp";
	#endif

	// The first free name; the names run out, so this always ends
	Common::String filename;
	for (uint number = 0;; number++) {
		filename = dosScreenshotFileName(currentTarget, number, extension);
		if (filename.empty()) {
			warning("Could not save screenshot: no free file name");
			return;
		}
		if (!Common::FSNode(screenshotsPath.appendComponent(filename)).exists())
			break;
	}

	if (saveScreenshot(screenshotsPath.appendComponent(filename))) {
		if (screenshotsPath.empty())
			debug("Saved screenshot '%s' in current directory", filename.c_str());
		else
			debug("Saved screenshot '%s' in directory '%s'", filename.c_str(),
			      screenshotsPath.toString(Common::Path::kNativeSeparator).c_str());
	} else {
		if (screenshotsPath.empty())
			warning("Could not save screenshot in current directory");
		else
			warning("Could not save screenshot in directory '%s'", screenshotsPath.toString(Common::Path::kNativeSeparator).c_str());
	}
}

bool DOSGraphicsManager::saveScreenshot(const Common::Path &path) const {
	if (!_modeSet || !_composite)
		return false;

	Common::DumpFile out;
	if (!out.open(path))
		return false;

	Graphics::Surface data;

	#ifdef USE_RGB_COLOR
	if (_physBpp > 1) {
		data.init(_physW, _physH, _physW * _physBpp, _composite, _physFormat);
		const bool success = writeScreenshot(out, data, nullptr);
		out.finalize();
		return success && !out.err();
	}
	#endif

	// The palette the screen shows now: the fixed 3-3-2 one for the overlay, the color cube for a dithered
	// high color game, otherwise the game's (the DAC keeps only the top 6 bits of each part)
	byte palette[256 * 3];
	#ifdef USE_RGB_COLOR
	uint8 cube[256][3];
	dosDitherPalette(cube);
	#endif
	for (int i = 0; i < 256; i++) {
		uint8 r, g, b;
		if (_overlayVisible) {
			dosPalette332(i, r, g, b);
			r *= 4;
			g *= 4;
			b *= 4;
			#ifdef USE_RGB_COLOR
		} else if (_dither) {
			r = cube[i][0] & 0xFC;
			g = cube[i][1] & 0xFC;
			b = cube[i][2] & 0xFC;
			#endif
		} else {
			r = _palette[i * 3] & 0xFC;
			g = _palette[i * 3 + 1] & 0xFC;
			b = _palette[i * 3 + 2] & 0xFC;
		}
		palette[i * 3 + 0] = r;
		palette[i * 3 + 1] = g;
		palette[i * 3 + 2] = b;
	}

	data.init(_physW, _physH, _physW, _composite, Graphics::PixelFormat::createFormatCLUT8());
	const bool success = writeScreenshot(out, data, palette);
	out.finalize();
	return success && !out.err();
}

void DOSGraphicsManager::saveTestScreenshot() {
	if (!_modeSet || _shotCount >= 9999)
		return;

	_shotCount++;
	#ifdef USE_PNG
	const Common::String name = Common::String::format("SHOT%04u.PNG", _shotCount);
	#else
	const Common::String name = Common::String::format("SHOT%04u.BMP", _shotCount);
	#endif
	warning("DOS test: screenshot %s %s", name.c_str(), saveScreenshot(Common::Path(name)) ? "saved" : "FAILED");
}

// Overlay

void DOSGraphicsManager::showOverlay(bool inGUI) {
	ensureVideoMode();
	// A banner on a blank screen (a game starting) would blank the menus or the debugger console too
	clearBanner();
	_overlayVisible = true;
	_cursorMapDirty = true;
	_cursorDirty = true;
	markAllDirty();
	_palettePending = true; // the overlay's colors once its pixels are drawn
	_dacKnown = false;

	if (_raiseOverlay && !_overlayRaised) {
		_gameModeW = _physW;
		_gameModeH = _physH;
		if (setRaisedOverlayMode()) {
			_overlayRaised = true;
		} else {
			_raiseOverlay = false;
			_screenChangeID++; // the GUI lays itself out for the size it got
		}
	}
}

// The menus and the debugger console of a 320x200 or 320x240 game are drawn at 640x480,
// not squeezed into the game's VGA mode; dos_gui_mode=320x200 keeps them there.
// Decided with the game's mode, so that the GUI lays out for that size before it shows the overlay
bool DOSGraphicsManager::overlayRaisesMode() {
	bool lowRes = _physW == kVgaWidth && (_physH == kVgaHeight || _physH == kModeXHeight) && !isLauncherContext();
	#ifdef USE_RGB_COLOR
	lowRes = lowRes && _physBpp == 1 && !_dither;
	#endif
	int guiW, guiH;
	return lowRes && chooseGuiMode(guiW, guiH);
}

// 640x480 for a raised overlay: in high color when the card has it, so that the game around the menus keeps its
// colors (dos_gui_depth=8: 256 colors, through the 3-3-2 palette)
bool DOSGraphicsManager::setRaisedOverlayMode() {
	#ifdef USE_RGB_COLOR
	if (!ConfMan.hasKey("dos_gui_depth") || ConfMan.get("dos_gui_depth") != "8") {
		const int pick = findHighColorMode(kMaxWidth, kMaxHeight);
		if (pick >= 0 && setPhysicalDirect(_direct[pick]))
			return true;
	}
	#endif
	return setPhysicalMode(kMaxWidth, kMaxHeight);
}

void DOSGraphicsManager::hideOverlay() {
	_overlayVisible = false;
	_cursorMapDirty = true;
	_cursorDirty = true;
	markAllDirty();
	_palettePending = true; // the game's colors once its pixels are drawn
	_dacKnown = false;

	if (_overlayRaised) {
		_overlayRaised = false;
		if (setPhysicalMode(_gameModeW, _gameModeH) && _screen.getPixels()) {
			_offX = (_physW - _screen.w) / 2;
			_offY = (_physH - _screen.h) / 2;
			_screenChangeID++;
		}
	}
}

// At the size the GUI is told: a raised overlay stays 640x480 while it is hidden and the game's mode is set
void DOSGraphicsManager::createOverlay() {
	_overlay.free();
	_overlay.create(getOverlayWidth(), getOverlayHeight(), getOverlayFormat());
	memset(_overlay.getPixels(), 0, _overlay.pitch * _overlay.h);
}

Graphics::PixelFormat DOSGraphicsManager::getOverlayFormat() const {
	return Graphics::PixelFormat(2, 5, 6, 5, 0, 11, 5, 0, 0); // RGB565
}

// The game screen, in the overlay's colors, as large a whole multiple as fits
// and centered
void DOSGraphicsManager::drawGameIntoOverlay() {
	if (!_screen.getPixels() || !_overlay.getPixels() || _overlay.format.bytesPerPixel != 2)
		return;

	int scale = MIN(_overlay.w / _screen.w, _overlay.h / _screen.h);
	if (scale < 1)
		return;

	uint16 table[256];
	for (int i = 0; i < 256; i++) {
		table[i] = ((_palette[i * 3] >> 3) << 11) | ((_palette[i * 3 + 1] >> 2) << 5) | (_palette[i * 3 + 2] >> 3);
	}

	const int ox = (_overlay.w - _screen.w * scale) / 2;
	const int oy = (_overlay.h - _screen.h * scale) / 2;

	for (int y = 0; y < _screen.h; y++) {
		const byte *src = (const byte *)_screen.getBasePtr(0, y);
		uint16 *first = (uint16 *)_overlay.getBasePtr(ox, oy + y * scale);
		for (int x = 0; x < _screen.w; x++) {
			uint16 overlayColor;
			if (_screen.format.bytesPerPixel == 1) {
				overlayColor = table[src[x]];
			} else {
				// A direct color game, whose format can differ from the overlay's
				const uint32 gameColor = dosReadPixel(src + x * _screen.format.bytesPerPixel, _screen.format.bytesPerPixel);
				if (_screen.format == _overlay.format) {
					overlayColor = (uint16)gameColor;
				} else {
					uint8 red, green, blue;
					_screen.format.colorToRGB(gameColor, red, green, blue);
					overlayColor = _overlay.format.RGBToColor(red, green, blue);
				}
			}
			for (int k = 0; k < scale; k++)
				first[x * scale + k] = overlayColor;
		}
		for (int s = 1; s < scale; s++)
			memcpy((byte *)first + s * _overlay.pitch, first, _screen.w * scale * 2);
	}
}

void DOSGraphicsManager::clearOverlay() {
	memset(_overlay.getPixels(), 0, _overlay.pitch * _overlay.h);

	// A dialog over a running game shows the game behind it, as on other ports
	if (!isLauncherContext())
		drawGameIntoOverlay();

	if (_overlayVisible)
		markAllDirty();
}

void DOSGraphicsManager::grabOverlay(Graphics::Surface &surface) const {
	for (int y = 0; y < _overlay.h && y < surface.h; y++) {
		memcpy(surface.getBasePtr(0, y), _overlay.getBasePtr(0, y),
		       _overlay.w * 2 < surface.pitch ? _overlay.w * 2 : surface.pitch);
	}
}

void DOSGraphicsManager::copyRectToOverlay(const void *buf, int pitch, int x, int y, int w, int h) {
	_overlay.copyRectToSurface(buf, pitch, x, y, w, h);

	if (_overlayVisible)
		addDirty(Common::Rect(x, y, x + w, y + h));
}

// Mouse cursor

bool DOSGraphicsManager::showMouse(bool visible) {
	bool wasVisible = _cursorVisible;
	_cursorVisible = visible;
	_cursorDirty = true;
	return wasVisible;
}

void DOSGraphicsManager::setHostMouse(int x, int y) {
	// updateScreen() notices the cursor has moved
	_hostMouseX = x;
	_hostMouseY = y;
}

void DOSGraphicsManager::getGameMouse(int &x, int &y) const {
	x = _hostMouseX;
	y = _hostMouseY;

	if (_overlayVisible || !_screen.getPixels())
		return;

	x = (x - _offX) / _gameScale;
	y = (y - _offY) / _gameScale;
	if (x < 0)
		x = 0;
	if (y < 0)
		y = 0;
	if (x >= _screen.w)
		x = _screen.w - 1;
	if (y >= _screen.h)
		y = _screen.h - 1;
}

void DOSGraphicsManager::warpMouse(int x, int y) {
	if (!_overlayVisible && _screen.getPixels()) {
		x = x * _gameScale + _offX;
		y = y * _gameScale + _offY;
	}

	if (x < 0)
		x = 0;
	if (y < 0)
		y = 0;
	if (x >= _physW)
		x = _physW - 1;
	if (y >= _physH)
		y = _physH - 1;

	_hostMouseX = x;
	_hostMouseY = y;
	dosMouseSetPosition(x, y);
}

void DOSGraphicsManager::setMouseCursor(const void *buf, uint w, uint h, int hotspotX, int hotspotY, uint32 keycolor, const Graphics::PixelFormat *format, const byte *mask, frac_t scaleX, frac_t scaleY) {
	// The old cursor image has to be erased from where it is
	_cursorDirty = true;

	delete[] _cursor;
	_cursor = nullptr;
	_cursorW = _cursorH = 0;
	delete[] _cursorSource;
	_cursorSource = nullptr;

	#ifdef USE_RGB_COLOR
	// Palettized cursors, and direct color ones for a direct color screen
	if (!buf || !w || !h || (format && format->bytesPerPixel > 4))
		return;

	_cursorBpp = format ? format->bytesPerPixel : 1;
	_cursorFormat = format ? *format : Graphics::PixelFormat::createFormatCLUT8();
	_cursorSource = new byte[w * h * _cursorBpp];
	memcpy(_cursorSource, buf, w * h * _cursorBpp);
	#else
	// Only palettized cursors can be drawn on an 8-bit screen
	if (!buf || !w || !h || (format && format->bytesPerPixel != 1))
		return;

	_cursorSource = new byte[w * h];
	memcpy(_cursorSource, buf, w * h);
	#endif
	_cursorSourceW = w;
	_cursorSourceH = h;
	_cursorSourceHotX = hotspotX;
	_cursorSourceHotY = hotspotY;
	_cursorScaleX = scaleX;
	_cursorScaleY = scaleY;
	_keycolor = keycolor;
	_cursorMapDirty = true;
	updateCursorScale();
}

// As SurfaceSdlGraphicsManager: a cursor scale of 0 keeps the cursor at its own size (the game screen is never scaled)
void DOSGraphicsManager::updateCursorScale() {
	if (!_cursorSource)
		return;

	uint bytesPerPixel = 1;
	#ifdef USE_RGB_COLOR
	bytesPerPixel = _cursorBpp;
	#endif
	const frac_t factorX = _cursorScaleX == 0 ? (frac_t)FRAC_ONE : _cursorScaleX * _gameScale;
	const frac_t factorY = _cursorScaleY == 0 ? (frac_t)FRAC_ONE : _cursorScaleY * _gameScale;
	if (_cursor && factorX == _cursorFactorX && factorY == _cursorFactorY)
		return;

	const uint scaledW = MAX<uint>(1, fracToInt(_cursorSourceW * factorX));
	const uint scaledH = MAX<uint>(1, fracToInt(_cursorSourceH * factorY));
	delete[] _cursor;
	_cursor = new byte[scaledW * scaledH * bytesPerPixel];

	// Nearest neighbor, so that the key color stays the key color
	for (uint row = 0; row < scaledH; row++) {
		const byte *sourceRow = _cursorSource + (row * _cursorSourceH / scaledH) * _cursorSourceW * bytesPerPixel;
		byte *scaledRow = _cursor + row * scaledW * bytesPerPixel;
		for (uint column = 0; column < scaledW; column++)
			memcpy(scaledRow + column * bytesPerPixel, sourceRow + (column * _cursorSourceW / scaledW) * bytesPerPixel, bytesPerPixel);
	}

	_cursorW = scaledW;
	_cursorH = scaledH;
	_hotX = fracToInt(_cursorSourceHotX * factorX);
	_hotY = fracToInt(_cursorSourceHotY * factorY);
	_cursorFactorX = factorX;
	_cursorFactorY = factorY;
	_cursorDirty = true;
}

void DOSGraphicsManager::setCursorPalette(const byte *colors, uint start, uint num) {
	if (start >= 256)
		return;
	if (start + num > 256)
		num = 256 - start;

	memcpy(_cursorPalette + start * 3, colors, num * 3);
	_cursorPaletteEnabled = true;
	_cursorMapDirty = true;
	_cursorDirty = true;
}

#ifdef USE_RGB_COLOR

// Direct color: a VESA mode of high color (15 and 16 bit, two bytes a pixel) or true
// color (24 and 32 bit), when it fits twice. The RGB565 overlay goes straight onto a
// 565 mode.
//
//   dos_16bit     false turns direct color off (256 colors only)
//   dos_truecolor false leaves the true color modes out (high color only)
//   dos_gui_depth auto (default) | 16 | 8: color depth of the menus

Graphics::PixelFormat DOSGraphicsManager::modeFormat(const VesaDirectMode &m) {
	return dosVesaModeFormat(m);
}

void DOSGraphicsManager::listDirectModes() {
	if (_directListed)
		return;
	_directListed = true;

	bool wanted = true;
	if (ConfMan.hasKey("dos_16bit"))
		wanted = ConfMan.getBool("dos_16bit");
	if (!wanted) {
		_modeNotes.push_back("DOSGFX: high color switched off");
		logModeNotes();
		return;
	}

	_directCount = VesaDisplay::listDirectModes(_direct, ARRAYSIZE(_direct));

	bool trueColorWanted = true;
	if (ConfMan.hasKey("dos_truecolor"))
		trueColorWanted = ConfMan.getBool("dos_truecolor");

	// Only the modes the monitor and the video memory can take
	int monitorW, monitorH;
	const bool haveMonitor = VesaDisplay::monitorSize(monitorW, monitorH);
	const long memory = (long)VesaDisplay::videoMemoryKB() * 1024;
	Common::String refused;
	int kept = 0;
	for (int i = 0; i < _directCount; i++) {
		const VesaDirectMode &m = _direct[i];
		const int bytesPerPixel = dosVesaBytesPerPixel(m.bpp);
		if (bytesPerPixel >= 3 && !trueColorWanted)
			continue;
		if (dosModeFits(m.width, m.height, m.pitch, bytesPerPixel, haveMonitor, monitorW, monitorH, memory))
			_direct[kept++] = m;
		else
			refused += Common::String::format(" %dx%dx%d", m.width, m.height, m.bpp);
	}
	_directCount = kept;
	noteRefusedModes(refused, haveMonitor, monitorW, monitorH, memory);

	Common::String list;
	for (int i = 0; i < _directCount && i < 24; i++)
		list += Common::String::format(" %dx%dx%d", _direct[i].width, _direct[i].height, _direct[i].bpp);
	_modeNotes.push_back(Common::String::format("DOSGFX: direct color modes:%s", _directCount ? list.c_str() : " none"));
	logModeNotes();
}

// The smallest mode that holds the game (one of its size if there is one), in the game's own format if possible;
// doubled when the card has no mode near the game's size
int DOSGraphicsManager::pickDirectMode(uint gameW, uint gameH, const Graphics::PixelFormat &format, VesaDirectMode &best) {
	listDirectModes();
	return dosPickDirectModeAndScale(_direct, _directCount, gameW, gameH, format, kGuiMaxWidth, kGuiMaxHeight, best);
}

void DOSGraphicsManager::buildLut(uint16 *&lut, const Graphics::PixelFormat &from, const Graphics::PixelFormat &to) {
	if (!lut)
		lut = new uint16[65536];

	for (uint32 p = 0; p < 65536; p++) {
		uint8 r, g, b;
		from.colorToRGB(p, r, g, b);
		lut[p] = (uint16)to.RGBToColor(r, g, b);
	}
}

bool DOSGraphicsManager::setPhysicalDirect(const VesaDirectMode &m) {
	_banner.clear();
	_bannerBlank = false;
	const Graphics::PixelFormat format = modeFormat(m);
	if (_modeSet && _physBpp > 1 && _physW == m.width && _physH == m.height && _physFormat == format)
		return true;

	_vesa.setPageLimit(pageFlipWanted() ? 2 : 1);
	if (!_vesa.setDirectMode(m.width, m.height, m.bpp, m.redPos)) {
		warning("DOSGFX: could not set the %dx%d %d-bit mode", m.width, m.height, m.bpp);
		return false;
	}

	_useVesa = true;
	_modeSet = true;
	logModeNotes();
	setupPageFlipping();
	_physW = m.width;
	_physH = m.height;
	_physBpp = format.bytesPerPixel;
	_physFormat = format;
	_dither = false;

	debug(1, "DOSGFX: VESA mode %dx%d, %d-bit color (%d-%d-%d), %s", _physW, _physH, m.bpp,
	        m.redSize, m.greenSize, m.blueSize, _vesa.isLinear() ? "linear framebuffer" : "banked access");

	// The frame that is sent to video memory, in the mode's bytes a pixel
	const size_t need = (size_t)_physW * _physH * _physBpp;
	if (need > _compositeSize) {
		delete[] _composite;
		_compositeSize = need;
		_composite = new byte[_compositeSize];
	}
	memset(_composite, 0, need);

	createOverlay();
	// A true color screen converts the overlay with crossBlit()
	if (_physFormat == getOverlayFormat() || _physBpp != 2) {
		delete[] _lutOverlay;
		_lutOverlay = nullptr;
	} else {
		buildLut(_lutOverlay, getOverlayFormat(), _physFormat);
	}

	_hostMouseX = _physW / 2;
	_hostMouseY = _physH / 2;
	dosMouseInit(_physW, _physH);

	_lastCursorRect = Common::Rect();
	markAllDirty();
	_cursorDirty = true;
	_cursorMapDirty = true;
	return true;
}

OSystem::TransactionError DOSGraphicsManager::endDeepTransaction() {
	if (_pendingW == 0 || _pendingH == 0 || _pendingW > kGuiMaxWidth || _pendingH > kGuiMaxHeight)
		return OSystem::kTransactionSizeChangeFailed;

	// Only a high color game can be dithered to 256 colors
	VesaDirectMode mode;
	const int scale = pickDirectMode(_pendingW, _pendingH, _pendingFormat, mode);
	if (!scale) {
		warning("DOSGFX: no %s color mode holds %ux%u", _pendingFormat.bytesPerPixel == 2 ? "high" : "direct", _pendingW, _pendingH);
		return _pendingFormat.bytesPerPixel == 2 ? endDitherTransaction() : OSystem::kTransactionFormatNotSupported;
	}
	if (!setPhysicalDirect(mode))
		return _pendingFormat.bytesPerPixel == 2 ? endDitherTransaction() : OSystem::kTransactionFormatNotSupported;

	_screen.free();
	_screen.create(_pendingW, _pendingH, _pendingFormat);
	memset(_screen.getPixels(), 0, _screen.pitch * _screen.h);

	// No mode near the game's size: doubled, so that it fills the screen
	_gameScale = scale;
	if (_gameScale > 1)
		debug(1, "DOSGFX: the %ux%u game is shown at %dx, the card has no smaller mode in its colors", _pendingW, _pendingH, _gameScale);
	_offX = (_physW - (int)_pendingW * _gameScale) / 2;
	_offY = (_physH - (int)_pendingH * _gameScale) / 2;

	// The game's pixels onto the card's, when they are laid out differently: high color
	// through a table, true color with crossBlit()
	if (_pendingFormat == _physFormat || _pendingFormat.bytesPerPixel != 2 || _physBpp != 2) {
		delete[] _lutGame;
		_lutGame = nullptr;
	} else {
		buildLut(_lutGame, _pendingFormat, _physFormat);
	}

	_overlayRaised = false;
	_raiseOverlay = false;
	markAllDirty();
	_cursorDirty = true;
	_screenChangeID++;
	return OSystem::kTransactionSuccess;
}

// A high color game on a 256 color screen, dithered, when no high color mode holds it
//
//   dos_16bit_fallback  false turns it off

bool DOSGraphicsManager::ditherAllowed() const {
	bool allowed = true;
	if (ConfMan.hasKey("dos_16bit_fallback"))
		allowed = ConfMan.getBool("dos_16bit_fallback");
	return allowed;
}

void DOSGraphicsManager::buildDitherTables() {
	const Graphics::PixelFormat &f = _screen.format;
	dosDitherChannelTable(_ditherR, f.rBits(), kDitherRed, kDitherMulRed);
	dosDitherChannelTable(_ditherG, f.gBits(), kDitherGreen, kDitherMulGreen);
	dosDitherChannelTable(_ditherB, f.bBits(), kDitherBlue, kDitherMulBlue);

	// For the cursor, which is crisp: its colors arrive as 8-bit components
	dosPlainChannelTable(_plainR, 8, kDitherRed, kDitherMulRed);
	dosPlainChannelTable(_plainG, 8, kDitherGreen, kDitherMulGreen);
	dosPlainChannelTable(_plainB, 8, kDitherBlue, kDitherMulBlue);
}

void DOSGraphicsManager::writeDitherDAC() {
	uint8 cube[256][3];
	dosDitherPalette(cube);
	writeDAC(&cube[0][0], 0, 256);
}

OSystem::TransactionError DOSGraphicsManager::endDitherTransaction() {
	if (!ditherAllowed()) {
		warning("DOSGFX: high color is not possible here and the 256 color fallback is switched off");
		return OSystem::kTransactionSizeChangeFailed;
	}

	// The 256 color mode: VGA 13h for a game of up to 320x200, 320x240 (VESA or Mode X) for one of up to
	// 320x240, otherwise the smallest VESA mode that holds the game (the game is centered in it)
	int modeW, modeH;
	if (_pendingW <= (uint)kVgaWidth && _pendingH <= (uint)kVgaHeight) {
		modeW = kVgaWidth;
		modeH = kVgaHeight;
	} else if (_pendingW <= (uint)kVgaWidth && _pendingH <= (uint)kModeXHeight) {
		modeW = kVgaWidth;
		modeH = kModeXHeight;
	} else {
		DosModeSize modes[64];
		int count = listFittingModes(modes, 64);
		bool found = false;
		modeW = modeH = 0;
		for (int i = 0; i < count; i++) {
			if (modes[i].w < (int)_pendingW || modes[i].h < (int)_pendingH)
				continue;
			if (modes[i].w > kGuiMaxWidth || modes[i].h > kGuiMaxHeight)
				continue;
			if (!found || (long)modes[i].w * modes[i].h < (long)modeW * modeH) {
				modeW = modes[i].w;
				modeH = modes[i].h;
				found = true;
			}
		}
		if (!found) {
			warning("DOSGFX: no 256 color mode holds %ux%u either", _pendingW, _pendingH);
			return OSystem::kTransactionSizeChangeFailed;
		}
	}

	if (!setPhysicalMode(modeW, modeH))
		return OSystem::kTransactionSizeChangeFailed;

	_screen.free();
	_screen.create(_pendingW, _pendingH, _pendingFormat);
	memset(_screen.getPixels(), 0, _screen.pitch * _screen.h);
	_gameScale = 1;
	_offX = (_physW - (int)_pendingW) / 2;
	_offY = (_physH - (int)_pendingH) / 2;

	_dither = true;
	buildDitherTables();
	_dacKnown = false;
	writeDitherDAC();
	warning("DOSGFX: %ux%u high color game shown in 256 colors (dithered) in a %dx%d mode", _pendingW, _pendingH, _physW, _physH);

	_overlayRaised = false;
	_raiseOverlay = false;
	markAllDirty();
	_cursorDirty = true;
	_cursorMapDirty = true;
	_screenChangeID++;
	return OSystem::kTransactionSuccess;
}

// The game pixels in r as palette indices, through the per-channel dither tables
void DOSGraphicsManager::renderRectDither(byte *dst, const Common::Rect &r) {
	const Graphics::PixelFormat &f = _screen.format;
	const int rs = f.rShift, gs = f.gShift, bs = f.bShift;
	const unsigned rm = (1u << f.rBits()) - 1, gm = (1u << f.gBits()) - 1, bm = (1u << f.bBits()) - 1;
	const bool haveGame = _screen.getPixels() && _screen.format.bytesPerPixel == 2;

	for (int y = r.top; y < r.bottom; y++) {
		byte *d = dst + y * _physW;
		const int gy = y - gameTop();

		// Outside the game screen: black (palette entry 0)
		if (!haveGame || gy < 0 || gy >= _screen.h) {
			memset(d + r.left, 0, r.width());
			continue;
		}

		const int gx0 = MAX<int>(r.left, gameLeft());
		const int gx1 = MIN<int>(r.right, gameLeft() + _screen.w);
		if (gx0 >= gx1) {
			memset(d + r.left, 0, r.width());
			continue;
		}

		if (gx0 > r.left)
			memset(d + r.left, 0, gx0 - r.left);

		// The matrix row of this screen line: four entries of 256 table slots each
		const uint8 *rt = _ditherR + (y & 3) * 4 * 256;
		const uint8 *gt = _ditherG + (y & 3) * 4 * 256;
		const uint8 *bt = _ditherB + (y & 3) * 4 * 256;

		const uint16 *s = (const uint16 *)_screen.getBasePtr(gx0 - gameLeft(), gy);

		// The unrolled conversion of the line (dos-dither.h; the unit tests check that it
		// gives the same bytes as doing the pixels one at a time)
		dosDitherRow(d, s, gx0, gx1, rt, gt, bt, rs, gs, bs, rm, gm, bm);

		if (gx1 < r.right)
			memset(d + gx1, 0, r.right - gx1);
	}
}

// A high color cursor on the 256 color screen: nearest color, no pattern
void DOSGraphicsManager::drawCursorDithered(byte *dst, const Common::Rect &clip) {
	const int ox = _hostMouseX - _hotX;
	const int oy = _hostMouseY - _hotY;

	const int y0 = MAX<int>(clip.top, oy);
	const int y1 = MIN<int>(clip.bottom, oy + (int)_cursorH);
	const int x0 = MAX<int>(clip.left, ox);
	const int x1 = MIN<int>(clip.right, ox + (int)_cursorW);

	for (int y = y0; y < y1; y++) {
		const byte *src = _cursor + ((y - oy) * _cursorW + (x0 - ox)) * _cursorBpp;
		byte *d = dst + y * _physW;
		for (int x = x0; x < x1; x++, src += _cursorBpp) {
			const uint32 color = dosReadPixel(src, _cursorBpp);
			if (color == _keycolor)
				continue;
			uint8 r, g, b;
			_cursorFormat.colorToRGB(color, r, g, b);
			d[x] = _plainR[r] + _plainG[g] + _plainB[b];
		}
	}
}

// The card's high color mode of this size, RGB565 ahead of 555 (the overlay's format: no true color); -1: none
int DOSGraphicsManager::findHighColorMode(int width, int height) {
	listDirectModes();

	int pick = -1;
	for (int i = 0; i < _directCount; i++) {
		if (_direct[i].width == width && _direct[i].height == height && dosVesaBytesPerPixel(_direct[i].bpp) == 2) {
			if (pick < 0 || (_direct[i].greenSize == 6 && _direct[pick].greenSize != 6))
				pick = i;
		}
	}
	return pick;
}

// Whether the menus get a high color mode, once their size is known
void DOSGraphicsManager::chooseGuiDepth() {
	_guiBpp = 8;

	Common::String depth("auto");
	if (ConfMan.hasKey("dos_gui_depth"))
		depth = ConfMan.get("dos_gui_depth");
	if (depth == "8")
		return;

	// The same size as the 256 color menu
	const int pick = findHighColorMode(_guiW, _guiH);
	if (pick < 0) {
		if (depth == "16")
			_modeWarnings.push_back(Common::String::format("DOSGFX: no high color mode of %dx%d; menus use 256 colors", _guiW, _guiH));
		return;
	}

	_guiBpp = 16;
	_guiRedPos = _direct[pick].redPos;
}

/** Render the game screen, or the overlay, for the pixels in r, at the direct color mode's bytes a pixel. */
void DOSGraphicsManager::renderRectDirect(byte *dst, const Common::Rect &r) {
	const size_t rowBytes = (size_t)_physW * _physBpp;

	if (_overlayVisible) {
		if (_physBpp != 2) {
			Graphics::crossBlit(dst + r.top * rowBytes + (size_t)r.left * _physBpp, (const byte *)_overlay.getBasePtr(r.left, r.top),
			                    rowBytes, _overlay.pitch, r.width(), r.height(), _physFormat, _overlay.format);
			return;
		}
		for (int y = r.top; y < r.bottom; y++) {
			const uint16 *src = (const uint16 *)_overlay.getBasePtr(0, y);
			uint16 *d = (uint16 *)(dst + y * rowBytes);
			if (!_lutOverlay) {
				memcpy(d + r.left, src + r.left, (size_t)r.width() * 2);
			} else {
				for (int x = r.left; x < r.right; x++)
					d[x] = _lutOverlay[src[x]];
			}
		}
		return;
	}

	// A 256 color game screen cannot be shown on a direct color one (it is only
	// there between a menu and the game that replaces it): black
	const bool haveGame = _screen.getPixels() && _screen.format.bytesPerPixel > 1;
	const int shownW = haveGame ? _screen.w * _gameScale : 0;
	const int shownH = haveGame ? _screen.h * _gameScale : 0;

	for (int y = r.top; y < r.bottom; y++) {
		byte *d = dst + y * rowBytes;
		const int shownY = y - gameTop();

		// Outside the game screen: black
		if (shownY < 0 || shownY >= shownH) {
			memset(d + (size_t)r.left * _physBpp, 0, (size_t)r.width() * _physBpp);
			continue;
		}

		const int gx0 = MAX<int>(r.left, gameLeft());
		const int gx1 = MIN<int>(r.right, gameLeft() + shownW);
		if (gx0 >= gx1) {
			memset(d + (size_t)r.left * _physBpp, 0, (size_t)r.width() * _physBpp);
			continue;
		}

		if (gx0 > r.left)
			memset(d + (size_t)r.left * _physBpp, 0, (size_t)(gx0 - r.left) * _physBpp);

		const int gy = shownY / _gameScale;
		if (_gameScale == 1) {
			convertGameRun(d + (size_t)gx0 * _physBpp, (const byte *)_screen.getBasePtr(gx0 - gameLeft(), gy), gx1 - gx0);
		} else if (shownY % _gameScale != 0 && y > r.top) {
			// The same game row as the line above
			memcpy(d + (size_t)gx0 * _physBpp, d - rowBytes + (size_t)gx0 * _physBpp, (size_t)(gx1 - gx0) * _physBpp);
		} else {
			const int firstColumn = (gx0 - gameLeft()) / _gameScale;
			const int lastColumn = (gx1 - 1 - gameLeft()) / _gameScale;
			convertGameRun(_gameRow, (const byte *)_screen.getBasePtr(firstColumn, gy), lastColumn - firstColumn + 1);

			const byte *source = _gameRow;
			int repeat = (gx0 - gameLeft()) % _gameScale;
			for (int x = gx0; x < gx1; x++) {
				dosWritePixel(d + (size_t)x * _physBpp, _physBpp, dosReadPixel(source, _physBpp));
				if (++repeat == _gameScale) {
					repeat = 0;
					source += _physBpp;
				}
			}
		}

		if (gx1 < r.right)
			memset(d + (size_t)gx1 * _physBpp, 0, (size_t)(r.right - gx1) * _physBpp);
	}
}

void DOSGraphicsManager::convertGameRun(byte *dst, const byte *src, int count) {
	if (_lutGame) {
		const uint16 *gamePixels = (const uint16 *)src;
		uint16 *shownPixels = (uint16 *)dst;
		for (int index = 0; index < count; index++)
			shownPixels[index] = _lutGame[gamePixels[index]];
	} else if (_screen.format == _physFormat) {
		memcpy(dst, src, (size_t)count * _physBpp);
	} else {
		Graphics::crossBlit(dst, src, count * _physBpp, count * _screen.format.bytesPerPixel, count, 1, _physFormat, _screen.format);
	}
}

void DOSGraphicsManager::rebuildCursorMapDirect() {
	_cursorMapDirty = false;

	// The colors of a palettized cursor, as pixels of the card's format
	const byte *pal = _cursorPaletteEnabled ? _cursorPalette : _palette;
	for (int i = 0; i < 256; i++)
		_cursorMapDirect[i] = _physFormat.RGBToColor(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]);
}

/** Draw the cursor into a direct color frame, but only the part inside clip. */
void DOSGraphicsManager::drawCursorDirect(byte *dst, const Common::Rect &clip) {
	if (_cursorMapDirty)
		rebuildCursorMapDirect();

	const size_t rowBytes = (size_t)_physW * _physBpp;
	const int ox = _hostMouseX - _hotX;
	const int oy = _hostMouseY - _hotY;

	const int y0 = MAX<int>(clip.top, oy);
	const int y1 = MIN<int>(clip.bottom, oy + (int)_cursorH);
	const int x0 = MAX<int>(clip.left, ox);
	const int x1 = MIN<int>(clip.right, ox + (int)_cursorW);
	const bool sameFormat = _cursorFormat == _physFormat;

	for (int y = y0; y < y1; y++) {
		byte *d = dst + y * rowBytes;
		const byte *src = _cursor + ((y - oy) * _cursorW + (x0 - ox)) * _cursorBpp;
		for (int x = x0; x < x1; x++, src += _cursorBpp) {
			const uint32 color = dosReadPixel(src, _cursorBpp);
			if (color == _keycolor)
				continue;

			uint32 shown;
			if (_cursorBpp == 1) {
				shown = _cursorMapDirect[color];
			} else if (sameFormat) {
				shown = color;
			} else {
				uint8 r, g, b;
				_cursorFormat.colorToRGB(color, r, g, b);
				shown = _physFormat.RGBToColor(r, g, b);
			}
			dosWritePixel(d + (size_t)x * _physBpp, _physBpp, shown);
		}
	}
}

// Redraw everything from scratch and compare with what is in video memory.
void DOSGraphicsManager::verifyFrameDirect() {
	const Common::Rect full(0, 0, _physW, _physH);
	const size_t bytes = (size_t)_physW * _physH * _physBpp;

	renderRect(_verifyBuf, full);
	drawCursor(_verifyBuf, full);
	drawBanner(_verifyBuf, full);
	_vesa.readAllDirect(_vramBuf);

	_verifyFrames++;

	if (memcmp(_verifyBuf, _vramBuf, bytes) != 0) {
		_verifyBad++;
		if (_verifyBad <= 5) {
			int first = 0, count = 0;
			for (int p = 0; p < _physW * _physH; p++) {
				if (memcmp(_verifyBuf + p * _physBpp, _vramBuf + p * _physBpp, _physBpp) != 0) {
					if (!count)
						first = p;
					count++;
				}
			}
			warning("DOSGFX verify: frame %u differs in %d pixels, first at x=%d y=%d (expected %x, video memory has %x)",
			        _verifyFrames, count, first % _physW, first / _physW, (unsigned int)dosReadPixel(_verifyBuf + first * _physBpp, _physBpp),
			        (unsigned int)dosReadPixel(_vramBuf + first * _physBpp, _physBpp));
		}
	}

	if (_verifyFrames == 20 || _verifyFrames == 200 || _verifyFrames == 1000 || _verifyFrames % 5000 == 0)
		warning("DOSGFX verify: %u frames checked, %u differed (%dx%d, %d%s%s)", _verifyFrames, _verifyBad,
		        _physW, _physH, _physFormat.bytesPerPixel * 8, _vesa.isLinear() ? ", VESA linear" : ", VESA banked",
		        _overlayVisible ? ", overlay" : "");
}

#endif // USE_RGB_COLOR
