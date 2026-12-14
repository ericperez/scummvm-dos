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

#if defined(USE_DOS_SDL)

#include <dpmi.h>
#include <go32.h>
#include <stdlib.h>
#include <string.h>
#include <sys/movedata.h>

#include "backends/graphics/dossdl/dossdl-graphics.h"
#include "backends/graphics/dos/dos-banner.h"
#include "backends/platform/dos/dos-files.h"
#include "backends/platform/dos/dos-backend.h"
#include "backends/graphics/dos/dos-modes.h"
#include "backends/graphics/dos/dos-vesa.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/str.h"
#include "common/textconsole.h"
#include "engines/engine.h"

// The largest the launcher's resolution may be, as in the dos backend (DOSGraphicsManager::kGuiMaxWidth)
enum {
	kGuiMaxWidth = 1600,
	kGuiMaxHeight = 1200
};

// The card's BIOS 8x8 font, for the banner, read once
static uint8 g_romFont[256 * 8];
static bool g_romFontLoaded = false;

static bool loadRomFont() {
	if (g_romFontLoaded)
		return true;

	__dpmi_regs regs;
	memset(&regs, 0, sizeof(regs));
	regs.x.ax = 0x1130; // get font information
	regs.h.bh = 3;      // the ROM 8x8 font
	__dpmi_int(0x10, &regs);
	const unsigned long address = ((unsigned long)regs.x.es << 4) + regs.x.bp;
	if (!address)
		return false;

	dosmemget(address, sizeof(g_romFont), g_romFont);
	g_romFontLoaded = true;
	return true;
}

DOSSdlGraphicsManager::DOSSdlGraphicsManager(SdlEventSource *sdlEventSource, SdlWindow *window) :
	SurfaceSdlGraphicsManager(sdlEventSource, window),
	_viewX(0), _viewY(0), _updateWarned(false), _bannerBlank(false),
	_videoMemory(0), _videoMemoryKnown(false), _modeRefusalLogged(false),
	_guiChosen(false), _guiValid(false), _guiWidth(0), _guiHeight(0), _startupLogged(false) {
	_banner[0] = '\0';

	// Whatever the configuration says: these are not features on DOS (hasFeature())
	_videoMode.fullscreen = true;
	_videoMode.filtering = false;
	_videoMode.stretchMode = STRETCH_CENTER;
	_videoMode.aspectRatioCorrection = false;
}

bool DOSSdlGraphicsManager::hasFeature(OSystem::Feature f) const {
	// Always full screen, and with no renderer the picture is shown 1:1, unfiltered and unrotated
	// (see SDL_SetVideoMode()). Aspect ratio correction would need a video mode 6/5 as high.
	if (f == OSystem::kFeatureFullscreenMode || f == OSystem::kFeatureFilteringMode ||
	        f == OSystem::kFeatureStretchMode || f == OSystem::kFeatureRotationMode ||
	        f == OSystem::kFeatureAspectRatioCorrection)
		return false;
	// SDL's DOS driver waits for the retrace before it shows the window's surface
	if (f == OSystem::kFeatureVSync)
		return true;
	return SurfaceSdlGraphicsManager::hasFeature(f);
}

void DOSSdlGraphicsManager::setFeatureState(OSystem::Feature f, bool enable) {
	// Not features on DOS (hasFeature()): the screen stays full screen, unfiltered and uncorrected whatever
	// the configuration says
	if (f == OSystem::kFeatureFullscreenMode || f == OSystem::kFeatureFilteringMode ||
	        f == OSystem::kFeatureAspectRatioCorrection)
		return;
	SurfaceSdlGraphicsManager::setFeatureState(f, enable);
}

int DOSSdlGraphicsManager::getDefaultStretchMode() const {
	return STRETCH_CENTER;
}

bool DOSSdlGraphicsManager::setStretchMode(int mode) {
	// The game's pixels are drawn 1:1 into the middle of the screen; the mouse has to be mapped the same way
	if (mode != STRETCH_CENTER)
		debug(1, "DOS: stretch mode %d ignored, the screen is always centered 1:1", mode);
	return true;
}

bool DOSSdlGraphicsManager::setRotationMode(Common::RotationMode rotation) {
	// The screen is never rotated: the window's surface is drawn as it is
	return rotation == Common::kRotationNormal;
}

OSystem::TransactionError DOSSdlGraphicsManager::endGFXTransaction() {
	// There is no renderer to shrink a picture larger than the video mode: lower a scale factor that would
	// need one larger than the card has. Unless the configuration sets one, a new screen size gets the
	// largest factor of the scaler that fits, to fill the screen. Done before the scaler is set up (hotswap).
	if (_transactionMode == kTransactionActive && _videoMode.screenWidth > 0 && _videoMode.screenHeight > 0) {
		const bool sizeChanged = !_oldVideoMode.setup || _oldVideoMode.screenWidth != _videoMode.screenWidth ||
		                         _oldVideoMode.screenHeight != _videoMode.screenHeight;
		int wantedFactor = _videoMode.scaleFactor;
		if (sizeChanged && ConfMan.getInt("scale_factor") == -1) {
			const Common::Array<uint> &scalerFactors = _scalerPlugins[_videoMode.scalerIndex]->get<ScalerPluginObject>().getFactors();
			for (uint index = 0; index < scalerFactors.size(); index++)
				wantedFactor = MAX<int>(wantedFactor, scalerFactors[index]);
		}

		const int factor = getFittingScaleFactor(_videoMode.screenWidth, _videoMode.screenHeight, false, wantedFactor);
		if (factor > _videoMode.scaleFactor)
			debug(1, "DOS: %dx%d raised from %dx to %dx to fill the screen",
			      _videoMode.screenWidth, _videoMode.screenHeight, _videoMode.scaleFactor, factor);
		else if (factor < _videoMode.scaleFactor)
			debug(1, "DOS: %dx%d at %dx needs a larger video mode than the card has; using %dx",
			      _videoMode.screenWidth, _videoMode.screenHeight, _videoMode.scaleFactor, factor);
		if (factor != _videoMode.scaleFactor) {
			if (!_scalerPlugins[_videoMode.scalerIndex]->get<ScalerPluginObject>().hasFactor(factor))
				_videoMode.scalerIndex = getDefaultScaler();
			_videoMode.scaleFactor = factor;
			if (_oldVideoMode.setup && _oldVideoMode.scaleFactor != factor)
				_transactionDetails.needHotswap = true;
			_transactionDetails.needUpdatescreen = true;
		}
	}

	return SurfaceSdlGraphicsManager::endGFXTransaction();
}

void DOSSdlGraphicsManager::copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) {
	// The game draws: the banner goes, and the whole screen is drawn again over where it was
	if (eraseBanner())
		_forceRedraw = true;
	SurfaceSdlGraphicsManager::copyRectToScreen(buf, pitch, x, y, w, h);
}

void DOSSdlGraphicsManager::unlockScreen() {
	// The game drew into the screen: the banner goes (the whole screen is drawn again)
	eraseBanner();
	SurfaceSdlGraphicsManager::unlockScreen();
}

void DOSSdlGraphicsManager::getDefaultResolution(uint &w, uint &h) {
	if (getGuiResolution(w, h))
		return;
	SurfaceSdlGraphicsManager::getDefaultResolution(w, h);
}

void DOSSdlGraphicsManager::internUpdateScreen() {
	// A dialog is on the screen: the banner is for the game that is starting
	if (_overlayVisible && _hwScreen && _overlayscreen && eraseBanner())
		_forceRedraw = true;
	SurfaceSdlGraphicsManager::internUpdateScreen();
}

SDL_Surface *DOSSdlGraphicsManager::SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags) {
	deinitializeRenderer();

	// The banner (such as the game that is starting) is blanked before the video mode changes
	if (eraseBanner())
		SDL_UpdateWindowSurface(_window->getSDLWindow());

	// SDL's DOS driver sets the chosen video mode only for a fullscreen window
	if (!createOrUpdateWindow(width, height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_FULLSCREEN))
		return nullptr;

	SDL_Window *sdlWindow = _window->getSDLWindow();
	if (!SDL_SetWindowFullscreenMode(sdlWindow, nullptr))
		warning("SDL_SetWindowFullscreenMode failed (%s)", SDL_GetError());
	if (!SDL_SyncWindow(sdlWindow))
		warning("SDL_SyncWindow failed (%s)", SDL_GetError());

	// The window's surface is the screen: no renderer or texture copying every frame
	SDL_Surface *windowSurface = nullptr;
	int modeWidth = 0, modeHeight = 0;
	SDL_PixelFormat modeFormat = SDL_PIXELFORMAT_UNKNOWN;

	// SDL's DOS driver may set a mode of the right size in another pixel format: choose the mode again and
	// make the surface again until it is in the mode's format (three tries)
	for (int attempt = 0; attempt < 3; attempt++) {
		// No mode holds the screen: fail, so that the transaction goes back to the screen there was, rather
		// than show part of a surface larger than the display
		if (!chooseVideoMode(width, height, modeWidth, modeHeight, modeFormat))
			return nullptr;
		SDL_DestroyWindowSurface(sdlWindow);
		windowSurface = SDL_GetWindowSurface(sdlWindow);
		if (!windowSurface || windowSurface->format == modeFormat)
			break;
		debug(1, "DOS: the window's surface is %s, not %s; choosing the mode again",
		      SDL_GetPixelFormatName(windowSurface->format), SDL_GetPixelFormatName(modeFormat));
	}
	if (!windowSurface) {
		warning("SDL_GetWindowSurface failed (%s)", SDL_GetError());
		return nullptr;
	}

	// V-Sync: the driver waits for the vertical retrace before it copies the surface or flips pages
	if (!SDL_SetWindowSurfaceVSync(sdlWindow, _videoMode.vsync ? 1 : SDL_WINDOW_SURFACE_VSYNC_DISABLED) && _videoMode.vsync) {
		warning("DOS: no V-Sync (%s)", SDL_GetError());
		_videoMode.vsync = false;
	}

	// The scalers and the launcher draw in 16 or 32 bits only: fail rather than draw into another depth
	const int bytesPerPixel = SDL_BYTESPERPIXEL(windowSurface->format);
	if (bytesPerPixel != 2 && bytesPerPixel != 4) {
		warning("DOS: no %dx%d video mode in 16 or 32 bits", width, height);
		return nullptr;
	}

	// What the driver sends to video memory is the part of the surface that is inside the mode
	const int visibleWidth = MIN(windowSurface->w, modeWidth);
	const int visibleHeight = MIN(windowSurface->h, modeHeight);
	// The scaler draws the whole hardware screen: a smaller surface would be drawn past its end
	if (visibleWidth < width || visibleHeight < height) {
		warning("DOS: only %dx%d of a %dx%d screen can be shown", visibleWidth, visibleHeight, width, height);
		return nullptr;
	}
	_windowWidth = visibleWidth;
	_windowHeight = visibleHeight;
	handleResize(_windowWidth, _windowHeight);

	SDL_FillSurfaceRect(windowSurface, nullptr, 0);
	debug(1, "DOS: screen %dx%d in a %s surface of %dx%d, %dx%d of it shown; game area %d,%d %dx%d, overlay area %d,%d %dx%d", width, height,
	      SDL_GetPixelFormatName(windowSurface->format), windowSurface->w, windowSurface->h, visibleWidth, visibleHeight,
	      _gameDrawRect.left, _gameDrawRect.top, _gameDrawRect.width(), _gameDrawRect.height(),
	      _overlayDrawRect.left, _overlayDrawRect.top, _overlayDrawRect.width(), _overlayDrawRect.height());

	// The screen is in a graphics mode now: what start-up found goes to the log, not the text screen
	logStartupNotes();

	_viewX = (visibleWidth - width) / 2;
	_viewY = (visibleHeight - height) / 2;
	return SDL_CreateSurfaceFrom(width, height, windowSurface->format,
	                             (Uint8 *)windowSurface->pixels + _viewY * windowSurface->pitch + _viewX * bytesPerPixel,
	                             windowSurface->pitch);
}

void DOSSdlGraphicsManager::SDL_UpdateRects(SDL_Surface *screen, int numrects, SDL_Rect *rects) {
	// The pixels are already in the window's surface; send it to video memory
	SDL_Window *sdlWindow = _window->getSDLWindow();
	drawBanner(SDL_GetWindowSurface(sdlWindow));
	if (!SDL_UpdateWindowSurface(sdlWindow) && !_updateWarned) {
		_updateWarned = true;
		warning("SDL_UpdateWindowSurface failed (%s)", SDL_GetError());
	}
}

Common::String DOSSdlGraphicsManager::getScreenshotFileName(const Common::String &target, uint screenshotNumber, const char *extension) const {
	// 8.3 without a long file name driver
	return dosScreenshotFileName(target, screenshotNumber, extension);
}

bool DOSSdlGraphicsManager::screenModeFits(const SDL_DisplayMode *mode) {
	if (!_videoMemoryKnown) {
		_videoMemoryKnown = true;
		_videoMemory = (long)VesaDisplay::videoMemoryKB() * 1024;
	}

	int monitorWidth, monitorHeight;
	const bool haveMonitor = VesaDisplay::monitorSize(monitorWidth, monitorHeight);
	if (dosModeFits(mode->w, mode->h, 0, SDL_BYTESPERPIXEL(mode->format), haveMonitor, monitorWidth, monitorHeight, _videoMemory))
		return true;

	if (!_modeRefusalLogged) {
		_modeRefusalLogged = true;
		if (haveMonitor && !dosModeFits(mode->w, mode->h, 0, SDL_BYTESPERPIXEL(mode->format), haveMonitor, monitorWidth, monitorHeight, 0))
			debug(1, "DOS: video modes larger than the monitor's %dx%d are not used (such as %dx%d)", monitorWidth, monitorHeight, mode->w, mode->h);
		else
			debug(1, "DOS: video modes larger than the card's %ld KB of video memory are not used (such as %dx%d)", _videoMemory / 1024, mode->w, mode->h);
	}
	return false;
}

int DOSSdlGraphicsManager::rankScreenMode(const SDL_DisplayMode *mode) {
	// dos_mode_max=<width>x<height> hides the larger modes, as a card with less video memory would
	int maxWidth = 0, maxHeight = 0;
	if (dosParseSize(ConfMan.get("dos_mode_max").c_str(), maxWidth, maxHeight) && (mode->w > maxWidth || mode->h > maxHeight))
		return -1;
	if (!screenModeFits(mode))
		return -1;

	if (mode->format == SDL_PIXELFORMAT_RGB565)
		return 0;
	if (SDL_ISPIXELFORMAT_INDEXED(mode->format) || SDL_ISPIXELFORMAT_FOURCC(mode->format))
		return -1;
	switch (SDL_BYTESPERPIXEL(mode->format)) {
	case 2:
		return 1;
	case 4:
		return 2;
	default:
		return -1;
	}
}

bool DOSSdlGraphicsManager::chooseVideoMode(int width, int height, int &modeWidth, int &modeHeight, SDL_PixelFormat &modeFormat) {
	modeWidth = modeHeight = 0;
	modeFormat = SDL_PIXELFORMAT_UNKNOWN;

	SDL_Window *sdlWindow = _window->getSDLWindow();
	int count = 0;
	SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(sdlWindow), &count);
	DosScreenMode candidates[64];
	const SDL_DisplayMode *sources[64];
	int candidateCount = 0;
	for (int modeIndex = 0; modes && modeIndex < count && candidateCount < ARRAYSIZE(candidates); modeIndex++) {
		candidates[candidateCount].w = modes[modeIndex]->w;
		candidates[candidateCount].h = modes[modeIndex]->h;
		candidates[candidateCount].rank = rankScreenMode(modes[modeIndex]);
		sources[candidateCount] = modes[modeIndex];
		candidateCount++;
	}
	const int best = dosChooseScreenMode(candidates, candidateCount, width, height);

	bool chosenOk = false;
	if (best < 0) {
		warning("DOS: no video mode of %dx%d or more in 16 or 32 bits", width, height);
	} else {
		const SDL_DisplayMode chosen = *sources[best];
		const char *formatName = SDL_GetPixelFormatName(chosen.format);
		// The driver sets the video mode only for a fullscreen window
		if (!(SDL_GetWindowFlags(sdlWindow) & SDL_WINDOW_FULLSCREEN) && (!SDL_SetWindowFullscreen(sdlWindow, true) || !SDL_SyncWindow(sdlWindow)))
			warning("DOS: could not make the window fullscreen: %s", SDL_GetError());
		if (!SDL_SetWindowFullscreenMode(sdlWindow, &chosen) || !SDL_SyncWindow(sdlWindow)) {
			warning("DOS: could not select the %dx%d %s video mode: %s", chosen.w, chosen.h, formatName, SDL_GetError());
		} else {
			debug(1, "DOS: video mode %dx%d, %s", chosen.w, chosen.h, formatName);
			modeWidth = chosen.w;
			modeHeight = chosen.h;
			modeFormat = chosen.format;
			chosenOk = true;
		}
	}
	SDL_free(modes);
	return chosenOk;
}

int DOSSdlGraphicsManager::getScreenModeSizes(DosModeSize *sizes, int maxCount) {
	int count = 0;
	int modeCount = 0;
	SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(SDL_GetPrimaryDisplay(), &modeCount);
	for (int modeIndex = 0; modes && modeIndex < modeCount && count < maxCount; modeIndex++) {
		if (rankScreenMode(modes[modeIndex]) < 0)
			continue;
		bool known = false;
		for (int sizeIndex = 0; sizeIndex < count; sizeIndex++)
			known = known || (sizes[sizeIndex].w == modes[modeIndex]->w && sizes[sizeIndex].h == modes[modeIndex]->h);
		if (!known) {
			sizes[count].w = modes[modeIndex]->w;
			sizes[count].h = modes[modeIndex]->h;
			count++;
		}
	}
	SDL_free(modes);
	return count;
}

bool DOSSdlGraphicsManager::getGuiResolution(uint &width, uint &height) {
	if (_guiChosen) {
		width = _guiWidth;
		height = _guiHeight;
		return _guiValid;
	}
	// Decided before the window opens, while the screen is in text mode: what was found is logged later, by
	// logStartupNotes()
	_guiChosen = true;

	Common::String setting("auto");
	if (ConfMan.hasKey("dos_gui_mode"))
		setting = ConfMan.get("dos_gui_mode");
	setting.toLowercase();

	if (setting == "320x200" || setting == "vga" || setting == "off" || setting == "small")
		return false;

	int explicitWidth = 0, explicitHeight = 0;
	const bool wantExplicit = setting != "auto" && dosParseSize(setting.c_str(), explicitWidth, explicitHeight);
	if (setting != "auto" && !wantExplicit)
		_guiWarnings.push_back(Common::String::format("DOSGFX: dos_gui_mode '%s' is not 'auto' or a size like 800x600; using auto", setting.c_str()));

	int maxWidth = 1024, maxHeight = 768;
	Common::String maxSetting;
	if (ConfMan.hasKey("dos_gui_max"))
		maxSetting = ConfMan.get("dos_gui_max");
	if (!maxSetting.empty() && !dosParseSize(maxSetting.c_str(), maxWidth, maxHeight)) {
		_guiWarnings.push_back(Common::String::format("DOSGFX: dos_gui_max '%s' is not a size like 1024x768; using 1024x768", maxSetting.c_str()));
		maxWidth = 1024;
		maxHeight = 768;
	}
	maxWidth = MIN<int>(maxWidth, kGuiMaxWidth);
	maxHeight = MIN<int>(maxHeight, kGuiMaxHeight);

	DosModeSize sizes[64];
	const int count = getScreenModeSizes(sizes, ARRAYSIZE(sizes));

	if (wantExplicit) {
		for (int sizeIndex = 0; sizeIndex < count; sizeIndex++) {
			if (sizes[sizeIndex].w == explicitWidth && sizes[sizeIndex].h == explicitHeight && explicitWidth <= kGuiMaxWidth && explicitHeight <= kGuiMaxHeight) {
				_guiWidth = explicitWidth;
				_guiHeight = explicitHeight;
				_guiValid = true;
				width = _guiWidth;
				height = _guiHeight;
				return true;
			}
		}
		_guiWarnings.push_back(Common::String::format("DOSGFX: no %dx%d mode; choosing one", explicitWidth, explicitHeight));
	}

	// What the monitor says it is (the modes larger than that are left out of sizes already)
	int nativeWidth = 0, nativeHeight = 0;
	const char *monitorNote = nullptr;
	const bool haveNative = VesaDisplay::monitorSize(nativeWidth, nativeHeight, &monitorNote);
	if (monitorNote && *monitorNote)
		_guiNotes.push_back(Common::String::format("DOSGFX: %s", monitorNote));

	DosModeSize best = { 0, 0 };
	if (!dosChooseGuiMode(sizes, count, maxWidth, maxHeight, haveNative, nativeWidth, nativeHeight, best)) {
		_guiWarnings.push_back(Common::String::format("DOSGFX: no 16 or 32-bit mode suits (limit %dx%d); the menus stay at 640x480", maxWidth, maxHeight));
		return false;
	}

	_guiWidth = best.w;
	_guiHeight = best.h;
	_guiValid = true;
	_guiNotes.push_back(Common::String::format("DOSGFX: menus use %dx%d (limit %dx%d)", _guiWidth, _guiHeight, maxWidth, maxHeight));
	width = _guiWidth;
	height = _guiHeight;
	return true;
}

int DOSSdlGraphicsManager::getFittingScaleFactor(int width, int height, bool aspect, int factor) {
	uint guiWidth, guiHeight;
	if (!g_engine && getGuiResolution(guiWidth, guiHeight) && width == (int)guiWidth && height == (int)guiHeight)
		return 1;

	DosModeSize sizes[64];
	const int count = getScreenModeSizes(sizes, ARRAYSIZE(sizes));
	return dosFitScaleFactor(sizes, count, width, height, aspect, factor);
}

void DOSSdlGraphicsManager::logStartupNotes() {
	if (_startupLogged)
		return;
	_startupLogged = true;

	for (uint note = 0; note < _guiWarnings.size(); note++)
		warning("%s", _guiWarnings[note].c_str());
	for (uint note = 0; note < _guiNotes.size(); note++)
		debug(1, "%s", _guiNotes[note].c_str());
	_guiWarnings.clear();
	_guiNotes.clear();

	// What the rest of the backend found (such as no TCP/IP stack for the local web server)
	dosLogStartup();
}

void DOSSdlGraphicsManager::showBanner(const char *text) {
	SDL_Window *sdlWindow = _window ? _window->getSDLWindow() : nullptr;
	SDL_Surface *surface = sdlWindow ? SDL_GetWindowSurface(sdlWindow) : nullptr;
	if (!surface || !*text)
		return;

	Common::strlcpy(_banner, text, sizeof(_banner));
	// Before a game starts, the banner goes on a blank screen
	_bannerBlank = g_engine == nullptr;
	if (drawBanner(surface))
		SDL_UpdateWindowSurface(sdlWindow);
}

bool DOSSdlGraphicsManager::drawBanner(SDL_Surface *surface) {
	if (!_banner[0] || !surface || !loadRomFont())
		return false;
	const DosBannerLayout layout = dosBannerLayout(surface->w, surface->h);
	Common::String lines;
	dosBannerWrap(_banner, layout.perLine, layout.maxLines, lines);

	const int bytesPerPixel = SDL_BYTESPERPIXEL(surface->format);
	if (bytesPerPixel != 2 && bytesPerPixel != 4)
		return false;
	const Uint32 color = SDL_MapSurfaceRGB(surface, 0, 255, 0);
	if (_bannerBlank)
		SDL_FillSurfaceRect(surface, nullptr, 0);

	int x = layout.margin, y = layout.margin;
	for (uint i = 0; i < lines.size(); i++) {
		const char c = lines[i];
		if (c == '\n') {
			x = layout.margin;
			y += layout.lineStep;
			continue;
		}

		const uint8 *glyph = g_romFont + (uint8)c * 8;
		for (int row = 0; row < 8; row++) {
			for (int col = 0; col < 8; col++) {
				if (!(glyph[row] & (0x80 >> col)))
					continue;
				for (int dy = 0; dy < layout.scale; dy++) {
					const int py = y + row * layout.scale + dy;
					if (py < 0 || py >= surface->h)
						continue;
					for (int dx = 0; dx < layout.scale; dx++) {
						const int px = x + col * layout.scale + dx;
						if (px < 0 || px >= surface->w)
							continue;
						Uint8 *q = (Uint8 *)surface->pixels + py * surface->pitch + px * bytesPerPixel;
						if (bytesPerPixel == 2)
							*(Uint16 *)q = (Uint16)color;
						else
							*(Uint32 *)q = color;
					}
				}
			}
		}
		x += layout.glyph;
	}
	return true;
}

bool DOSSdlGraphicsManager::eraseBanner() {
	if (!_banner[0])
		return false;
	_banner[0] = '\0';
	_bannerBlank = false;

	SDL_Surface *surface = _window && _window->getSDLWindow() ? SDL_GetWindowSurface(_window->getSDLWindow()) : nullptr;
	if (surface)
		SDL_FillSurfaceRect(surface, nullptr, 0);
	return true;
}

#endif
