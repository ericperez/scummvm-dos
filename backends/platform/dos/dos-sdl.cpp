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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/movedata.h>
#include <time.h>
#include <unistd.h>

#include "backends/fs/posix/posix-fs-factory.h"
#include "backends/events/sdl/sdl-events.h"
#include "backends/graphics/sdl/sdl-graphics.h"
#include "backends/platform/dos/dos-banner.h"
#include "backends/platform/dos/dos-cdaudio.h"
#include "backends/platform/dos/dos-files.h"
#include "backends/platform/dos/dos-modes.h"
#include "backends/platform/dos/dos-mouse.h"
#include "backends/platform/dos/dos-net.h"
#include "backends/platform/dos/dos-openmpt.h"
#include "backends/platform/dos/dos-sdl.h"
#include "backends/platform/dos/dos-vesa.h"
#include "backends/platform/sdl/sdl-sys.h"
#include "backends/saves/default/default-saves.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "common/fs.h"
#include "common/str-array.h"
#include "engines/engine.h"
#include "graphics/paletteman.h"
#include "gui/gui-manager.h"
#ifdef USE_PNG
#include "image/png.h"
#else
#include "image/bmp.h"
#endif

void dosOplSilence();

/**
 * SDL's DOS sound thread is cooperative and makes one device buffer (~23 ms) per turn, so a slow
 * event loop starves the card: give it several turns per poll (cheap once the ring is full).
 */
class DOSAudioPumpEventSource : public Common::EventSource {
public:
	DOSAudioPumpEventSource(Common::EventSource *source) : _source(source) {}

	bool pollEvent(Common::Event &event) override {
		for (int i = 0; i < kAudioTurns; i++)
			SDL_Delay(0);
		return _source->pollEvent(event);
	}

	bool allowMapping() const override {
		return _source->allowMapping();
	}

private:
	// SDL's ring holds four device buffers; one more turn comes with the poll's own pump
	enum { kAudioTurns = 3 };

	Common::EventSource *_source;
};

// The card's video memory in bytes (0 if it does not say), asked once, and whether a mode was refused yet
static bool g_videoMemoryKnown = false;
static long g_videoMemory = 0;
static bool g_modeRefusalLogged = false;

/**
 * Whether the monitor (when its size is known) and the card's video memory can take a video mode (see
 * dosModeFits()). The first mode refused is logged.
 */
static bool dosScreenModeFits(const SDL_DisplayMode *mode) {
	if (!g_videoMemoryKnown) {
		g_videoMemoryKnown = true;
		g_videoMemory = (long)VesaDisplay::videoMemoryKB() * 1024;
	}
	const long memory = g_videoMemory;

	int monitorW, monitorH;
	const bool haveMonitor = VesaDisplay::monitorSize(monitorW, monitorH);
	if (dosModeFits(mode->w, mode->h, 0, SDL_BYTESPERPIXEL(mode->format), haveMonitor, monitorW, monitorH, memory))
		return true;

	if (!g_modeRefusalLogged) {
		g_modeRefusalLogged = true;
		if (haveMonitor && !dosModeFits(mode->w, mode->h, 0, SDL_BYTESPERPIXEL(mode->format), haveMonitor, monitorW, monitorH, 0))
			debug(1, "DOS: video modes larger than the monitor's %dx%d are not used (such as %dx%d)", monitorW, monitorH, mode->w, mode->h);
		else
			debug(1, "DOS: video modes larger than the card's %ld KB of video memory are not used (such as %dx%d)", memory / 1024, mode->w, mode->h);
	}
	return false;
}

/**
 * How well a video mode's pixel format suits the screen (see DosScreenMode): -1 if it is unusable, as the
 * scalers and the launcher draw in 16 or 32 bits only, or if the monitor or the video memory cannot take it.
 * Testing aid: SCUMMVM_DOS_MODE_MAX=<width>x<height> hides the larger modes, as a card with less video memory
 * would.
 */
static int dosScreenModeRank(const SDL_DisplayMode *mode) {
	int maxW = 0, maxH = 0;
	const char *max = getenv("SCUMMVM_DOS_MODE_MAX");
	if (max && dosParseSize(max, maxW, maxH) && (mode->w > maxW || mode->h > maxH))
		return -1;
	if (!dosScreenModeFits(mode))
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

/**
 * Set the video mode for a screen of this size (see dosChooseScreenMode()), rather than the one SDL's DOS
 * driver would take.
 *
 * @param modeWidth, modeHeight  the size of the mode chosen, 0 if there is none
 * @param modeFormat             its pixel format, SDL_PIXELFORMAT_UNKNOWN if there is none
 * @return true if the mode was set; false if no mode holds the screen or setting it failed
 */
bool dosChooseVideoMode(SDL_Window *window, int width, int height, int &modeWidth, int &modeHeight, SDL_PixelFormat &modeFormat) {
	modeWidth = modeHeight = 0;
	modeFormat = SDL_PIXELFORMAT_UNKNOWN;

	int count = 0;
	SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(window), &count);
	DosScreenMode candidates[64];
	const SDL_DisplayMode *sources[64];
	int candidateCount = 0;
	for (int i = 0; modes && i < count && candidateCount < ARRAYSIZE(candidates); i++) {
		candidates[candidateCount].w = modes[i]->w;
		candidates[candidateCount].h = modes[i]->h;
		candidates[candidateCount].rank = dosScreenModeRank(modes[i]);
		sources[candidateCount] = modes[i];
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
		if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) && (!SDL_SetWindowFullscreen(window, true) || !SDL_SyncWindow(window)))
			warning("DOS: could not make the window fullscreen: %s", SDL_GetError());
		if (!SDL_SetWindowFullscreenMode(window, &chosen) || !SDL_SyncWindow(window)) {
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

/**
 * The sizes of the video modes the screen can use (16 or 32 bits), each once.
 *
 * @return how many were written to sizes
 */
static int dosScreenModeSizes(DosModeSize *sizes, int maxCount) {
	int count = 0;
	int modeCount = 0;
	SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(SDL_GetPrimaryDisplay(), &modeCount);
	for (int i = 0; modes && i < modeCount && count < maxCount; i++) {
		if (dosScreenModeRank(modes[i]) < 0)
			continue;
		bool known = false;
		for (int j = 0; j < count; j++)
			known = known || (sizes[j].w == modes[i]->w && sizes[j].h == modes[i]->h);
		if (!known) {
			sizes[count].w = modes[i]->w;
			sizes[count].h = modes[i]->h;
			count++;
		}
	}
	SDL_free(modes);
	return count;
}

// The launcher's resolution, once chosen (dosGuiResolution()), and the largest it may be
enum {
	kGuiMaxWidth = 1600,
	kGuiMaxHeight = 1200
};
static bool g_guiChosen = false, g_guiValid = false;
static uint g_guiW = 0, g_guiH = 0;

// What choosing it found: decided before the window opens, while the screen is in text mode, so logged
// by dosLogStartup(). Made on first use: a global object would need a global constructor
static Common::StringArray *g_guiNotes = nullptr;    ///< as debug messages
static Common::StringArray *g_guiWarnings = nullptr; ///< what went wrong, as warnings

/** Keep a note for dosLogStartup() to log as a debug message. */
static void addGuiNote(const Common::String &note) {
	if (!g_guiNotes)
		g_guiNotes = new Common::StringArray();
	g_guiNotes->push_back(note);
}

/** Keep a note of what went wrong for dosLogStartup() to warn. */
static void addGuiWarning(const Common::String &note) {
	if (!g_guiWarnings)
		g_guiWarnings = new Common::StringArray();
	g_guiWarnings->push_back(note);
}

/**
 * The launcher's resolution, picked as DOSGraphicsManager::chooseGuiMode() does (same settings and limits),
 * from the modes the screen can use. Decided once.
 *
 * @return false to keep the launcher at 320x200 (shown at 640x480).
 */
bool dosGuiResolution(uint &width, uint &height) {
	if (g_guiChosen) {
		width = g_guiW;
		height = g_guiH;
		return g_guiValid;
	}
	g_guiChosen = true;

	Common::String setting("auto");
	if (ConfMan.hasKey("dos_gui_mode"))
		setting = ConfMan.get("dos_gui_mode");
	if (const char *env = getenv("SCUMMVM_DOS_GUI_MODE"))
		setting = env;
	setting.toLowercase();

	if (setting == "320x200" || setting == "vga" || setting == "off" || setting == "small")
		return false;

	int explicitW = 0, explicitH = 0;
	const bool wantExplicit = setting != "auto" && dosParseSize(setting.c_str(), explicitW, explicitH);
	if (setting != "auto" && !wantExplicit)
		addGuiWarning(Common::String::format("DOSGFX: dos_gui_mode '%s' is not 'auto' or a size like 800x600; using auto", setting.c_str()));

	int maxW = 1024, maxH = 768;
	Common::String maxSetting;
	if (ConfMan.hasKey("dos_gui_max"))
		maxSetting = ConfMan.get("dos_gui_max");
	if (const char *env = getenv("SCUMMVM_DOS_GUI_MAX"))
		maxSetting = env;
	if (!maxSetting.empty() && !dosParseSize(maxSetting.c_str(), maxW, maxH)) {
		addGuiWarning(Common::String::format("DOSGFX: dos_gui_max '%s' is not a size like 1024x768; using 1024x768", maxSetting.c_str()));
		maxW = 1024;
		maxH = 768;
	}
	// The largest the menus may be, as in the dos backend (DOSGraphicsManager::kGuiMaxWidth)
	maxW = MIN<int>(maxW, kGuiMaxWidth);
	maxH = MIN<int>(maxH, kGuiMaxHeight);

	DosModeSize sizes[64];
	const int count = dosScreenModeSizes(sizes, ARRAYSIZE(sizes));

	if (wantExplicit) {
		for (int i = 0; i < count; i++) {
			if (sizes[i].w == explicitW && sizes[i].h == explicitH && explicitW <= kGuiMaxWidth && explicitH <= kGuiMaxHeight) {
				g_guiW = explicitW;
				g_guiH = explicitH;
				g_guiValid = true;
				width = g_guiW;
				height = g_guiH;
				return true;
			}
		}
		addGuiWarning(Common::String::format("DOSGFX: no %dx%d mode; choosing one", explicitW, explicitH));
	}

	// What the monitor says it is (the modes larger than that are left out of sizes already)
	int nativeW = 0, nativeH = 0;
	const char *monitorNote = nullptr;
	const bool haveNative = VesaDisplay::monitorSize(nativeW, nativeH, &monitorNote);
	if (*monitorNote)
		addGuiNote(Common::String::format("DOSGFX: %s", monitorNote));

	DosModeSize best;
	if (!dosChooseGuiMode(sizes, count, maxW, maxH, haveNative, nativeW, nativeH, best)) {
		addGuiWarning(Common::String::format("DOSGFX: no 16 or 32-bit mode suits (limit %dx%d); the menus stay at 640x480", maxW, maxH));
		return false;
	}

	g_guiW = best.w;
	g_guiH = best.h;
	g_guiValid = true;
	addGuiNote(Common::String::format("DOSGFX: menus use %dx%d (limit %dx%d)", g_guiW, g_guiH, maxW, maxH));
	width = g_guiW;
	height = g_guiH;
	return true;
}

/**
 * The scale factor for a screen of this size, no larger than the one asked for: the largest at which a video
 * mode holds it (see dosFitScaleFactor()). The launcher is always 1x, at the resolution chosen for it.
 */
int dosScreenScaleFactor(int width, int height, bool aspect, int factor) {
	uint guiWidth, guiHeight;
	if (!g_engine && dosGuiResolution(guiWidth, guiHeight) && width == (int)guiWidth && height == (int)guiHeight)
		return 1;

	DosModeSize sizes[64];
	const int count = dosScreenModeSizes(sizes, ARRAYSIZE(sizes));
	return dosFitScaleFactor(sizes, count, width, height, aspect, factor);
}

/** The start-up banner, as in the dos backend: green text in the card's BIOS font until the game draws */
static char g_banner[256];       ///< the text as logged
static bool g_bannerBlank = false; ///< shown before the game started: the rest of the screen is black
static uint8 g_romFont[256 * 8];
static bool g_romFontLoaded = false;

static bool loadRomFont() {
	if (g_romFontLoaded)
		return true;

	__dpmi_regs r;
	memset(&r, 0, sizeof(r));
	r.x.ax = 0x1130; // get font information
	r.h.bh = 3;      // the ROM 8x8 font
	__dpmi_int(0x10, &r);
	const unsigned long address = ((unsigned long)r.x.es << 4) + r.x.bp;
	if (!address)
		return false;

	dosmemget(address, sizeof(g_romFont), g_romFont);
	g_romFontLoaded = true;
	return true;
}

// Draw the banner, if there is one, into the window's surface. Returns true if it is there to be shown.
bool dosBannerDraw(SDL_Surface *surface) {
	if (!g_banner[0] || !surface || !loadRomFont())
		return false;
	const DosBannerLayout layout = dosBannerLayout(surface->w, surface->h);
	Common::String lines;
	dosBannerWrap(g_banner, layout.perLine, layout.maxLines, lines);

	const int bpp = SDL_BYTESPERPIXEL(surface->format);
	if (bpp != 2 && bpp != 4)
		return false;
	const Uint32 color = SDL_MapSurfaceRGB(surface, 0, 255, 0);
	if (g_bannerBlank)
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
						Uint8 *q = (Uint8 *)surface->pixels + py * surface->pitch + px * bpp;
						if (bpp == 2)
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

// The game draws: the banner is done with. Returns true if there was one.
bool dosBannerClear() {
	if (!g_banner[0])
		return false;
	g_banner[0] = '\0';
	g_bannerBlank = false;
	return true;
}

// Show text on the screen now
static void dosBannerShow(const char *text) {
	int count = 0;
	SDL_Window **windows = SDL_GetWindows(&count);
	SDL_Window *window = count ? windows[0] : nullptr;
	SDL_free(windows);
	SDL_Surface *surface = window ? SDL_GetWindowSurface(window) : nullptr;
	if (!surface || !*text)
		return;

	Common::strlcpy(g_banner, text, sizeof(g_banner));
	// Before a game starts, the banner goes on a blank screen
	g_bannerBlank = g_engine == nullptr;
	if (dosBannerDraw(surface))
		SDL_UpdateWindowSurface(window);
}

// The MIDI driver calls this while it waits on the MPU-401. SDL's DOS threads
// are cooperative and the sound card is fed from one of them, so give it a turn.
void dosPumpAudio() {
	SDL_Delay(0);
}

// Called once the window is open (base/main.cpp): what start-up found goes to the log, not the text screen
void dosLogStartup() {
	if (g_guiWarnings) {
		for (uint note = 0; note < g_guiWarnings->size(); note++)
			warning("%s", (*g_guiWarnings)[note].c_str());
		delete g_guiWarnings;
		g_guiWarnings = nullptr;
	}
	if (g_guiNotes) {
		for (uint i = 0; i < g_guiNotes->size(); i++)
			debug(1, "%s", (*g_guiNotes)[i].c_str());
		delete g_guiNotes;
		g_guiNotes = nullptr;
	}

	#ifdef USE_SDL_NET
	// Warns if there is no TCP/IP stack for the local web server
	dosNetworkAvailable();
	#endif
}

OSystem_SDL_DOS::OSystem_SDL_DOS() :
	_shotEveryMs(0), _shotsTaken(0), _shotAtMs(0), _saveShotEveryMs(0), _saveShotAtMs(0), _rtlAtMs(0), _rtlSent(false), _quitAtMs(0), _quitSent(false),
	_earlyLogDone(false) {
	_lastError[0] = '\0';
	_fsFactory = new POSIXFilesystemFactory();
}

// SDL's own messages go through logMessage(): stderr would be drawn over the graphics
static void SDLCALL dosSdlLog(void *userdata, int category, SDL_LogPriority priority, const char *message) {
	const LogMessageType::Type type = priority >= SDL_LOG_PRIORITY_ERROR ? LogMessageType::kError :
	                                  priority >= SDL_LOG_PRIORITY_WARN ? LogMessageType::kWarning : LogMessageType::kDebug;
	g_system->logMessage(type, (Common::String("SDL: ") + message + "\n").c_str());
}

/**
 * Self-test (SCUMMVM_DOS_PALTEST=1): a palette update of a few colours, such as a SCUMM game makes every
 * frame, must leave the other colours on the screen as they were. Logs "PALTEST: OK" or "PALTEST: FAILED".
 *
 * @param gfx  the graphics manager, whose screenshot (the screen after the palette) is checked
 */
static void dosPaletteSelfTest(SdlGraphicsManager *gfx) {
	enum {
		kColour = 200,      // what the screen is filled with
		kUpdated = 16,      // the colours updated afterwards: 0 to 15
		kTolerance = 8      // a 16-bit screen keeps 5 or 6 bits of each component
	};

	g_system->beginGFXTransaction();
	g_system->initSize(320, 200);
	if (g_system->endGFXTransaction() != OSystem::kTransactionSuccess) {
		warning("PALTEST: FAILED: no 320x200 screen");
		return;
	}

	byte palette[256 * 3];
	for (int i = 0; i < 256; i++) {
		palette[i * 3 + 0] = i;
		palette[i * 3 + 1] = 255 - i;
		palette[i * 3 + 2] = 0x80;
	}
	g_system->getPaletteManager()->setPalette(palette, 0, 256);
	g_system->fillScreen(kColour);
	g_system->updateScreen();

	// Colours 0 to 15 change; colour kColour does not
	for (int i = 0; i < kUpdated * 3; i++)
		palette[i] ^= 0xFF;
	g_system->getPaletteManager()->setPalette(palette, 0, kUpdated);
	g_system->updateScreen();

	const Common::Path name("PALTEST.PNG");
	if (!gfx->saveScreenshot(name)) {
		warning("PALTEST: FAILED: no screenshot");
		return;
	}
	Common::SeekableReadStream *stream = Common::FSNode(name).createReadStream();
	#ifdef USE_PNG
	Image::PNGDecoder decoder;
	#else
	Image::BitmapDecoder decoder;
	#endif
	const bool loaded = stream && decoder.loadStream(*stream);
	delete stream;
	const Graphics::Surface *shot = loaded ? decoder.getSurface() : nullptr;
	if (!shot || shot->format.isCLUT8()) {
		warning("PALTEST: FAILED: the screenshot cannot be read");
		return;
	}

	byte r, g, b;
	shot->format.colorToRGB(shot->getPixel(shot->w / 2, shot->h / 2), r, g, b);
	const byte *want = palette + kColour * 3;
	if (ABS(r - want[0]) > kTolerance || ABS(g - want[1]) > kTolerance || ABS(b - want[2]) > kTolerance)
		warning("PALTEST: FAILED: colour %d is %d,%d,%d on the screen after colours 0-%d changed, not %d,%d,%d",
		        kColour, r, g, b, kUpdated - 1, want[0], want[1], want[2]);
	else
		warning("PALTEST: OK colour %d is %d,%d,%d on the screen after colours 0-%d changed", kColour, r, g, b, kUpdated - 1);
}

void OSystem_SDL_DOS::initBackend() {
	SDL_SetLogOutputFunction(dosSdlLog, nullptr);

	// The 320x200 menu's bitmap font is distorted when scaled, as in the dos backend
	ConfMan.registerDefault("gui_disable_fixed_font_scaling", true);

	// Savegames whose names do not fit 8.3 are found with or without a long file name driver
	_savefileManager = dosCreateSaveFileManager();

	// Without a mouse driver SDL goes without a mouse and says nothing: said now, while the screen is still in
	// text mode, and again on leaving
	dosCheckMouseDriver();

	// 2048-frame device buffers (SDL's default is 1024), so a game loop that polls only every 100 ms or so
	// plays without breaks, at the price of more latency (SDL_AUDIO_DEVICE_SAMPLE_FRAMES overrides it)
	SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "2048");

	// SDL's own event source, behind one that gives the sound thread its turns
	_eventSource = new SdlEventSource();
	_eventSourceWrapper = new DOSAudioPumpEventSource(_eventSource);

	OSystem_SDL::initBackend();
	flushEarlyLog();

	// SCUMMVM_DOS_SHOTS=n: a screenshot every n seconds, as in the own backend
	if (const char *shots = getenv("SCUMMVM_DOS_SHOTS")) {
		_shotEveryMs = (uint32)atoi(shots) * 1000;
		_shotAtMs = _shotEveryMs;
	}
	// SCUMMVM_DOS_SAVESHOTS=n: every n seconds, the screenshot the hotkey takes
	if (const char *saveShots = getenv("SCUMMVM_DOS_SAVESHOTS")) {
		_saveShotEveryMs = (uint32)atoi(saveShots) * 1000;
		_saveShotAtMs = _saveShotEveryMs;
	}
	// SCUMMVM_DOS_RTL=n: return to the launcher after n seconds, as in the own backend
	if (const char *rtl = getenv("SCUMMVM_DOS_RTL"))
		_rtlAtMs = (uint32)atoi(rtl) * 1000;
	if (const char *quit = getenv("SCUMMVM_DOS_QUITAT"))
		_quitAtMs = (uint32)atoi(quit) * 1000;

	if (getenv("SCUMMVM_DOS_PALTEST")) {
		if (SdlGraphicsManager *gfx = dynamic_cast<SdlGraphicsManager *>(_graphicsManager))
			dosPaletteSelfTest(gfx);
	}
	if (getenv("SCUMMVM_DOS_SAVETEST"))
		dosSaveSelfTest();
}

void OSystem_SDL_DOS::delayMillis(uint msecs) {
	const uint32 now = getMillis();

	if (_shotEveryMs && now >= _shotAtMs) {
		#ifdef USE_PNG
		Common::String name = Common::String::format("SHOT%04u.PNG", (uint)++_shotsTaken);
		#else
		Common::String name = Common::String::format("SHOT%04u.BMP", (uint)++_shotsTaken);
		#endif
		_shotAtMs = now + _shotEveryMs;
		if (SdlGraphicsManager *gfx = dynamic_cast<SdlGraphicsManager *>(_graphicsManager))
			warning("DOS test: screenshot %s %s", name.c_str(), gfx->saveScreenshot(Common::Path(name)) ? "saved" : "FAILED");
	}

	if (_saveShotEveryMs && now >= _saveShotAtMs) {
		_saveShotAtMs = now + _saveShotEveryMs;
		warning("DOS test: taking a screenshot as the hotkey does");
		saveScreenshot();
	}

	if (_rtlAtMs && !_rtlSent && now >= _rtlAtMs) {
		_rtlSent = true;
		Common::Event rtlEvent;
		rtlEvent.type = Common::EVENT_RETURN_TO_LAUNCHER;
		_eventManager->pushEvent(rtlEvent);
		warning("DOS test: returning to the launcher");
	}

	if (_quitAtMs && !_quitSent && now >= _quitAtMs) {
		_quitSent = true;
		Common::Event quitEvent;
		quitEvent.type = Common::EVENT_QUIT;
		_eventManager->pushEvent(quitEvent);
		warning("DOS test: quitting");
	}

	OSystem_SDL::delayMillis(msecs);
}

// Write what was logged before the log file was open (OSystem_SDL::initBackend() opens it)
void OSystem_SDL_DOS::flushEarlyLog() {
	if (_logger && !_logFilePath.empty() && !_earlyLog.empty())
		_logger->print(_earlyLog.c_str());
	_earlyLog.clear();
	_earlyLogDone = true;
}

void OSystem_SDL_DOS::logMessage(LogMessageType::Type type, const char *message) {
	if (!_earlyLogDone) {
		if (_logger && !_logFilePath.empty())
			flushEarlyLog();
		else if (_earlyLog.size() < 65536)
			_earlyLog += message;
	}

	// With a window open the screen is in a graphics mode: messages go to the log file only
	int windows = 0;
	SDL_free(SDL_GetWindows(&windows));
	if (!windows) {
		OSystem_SDL::logMessage(type, message);
		return;
	}

	if (type == LogMessageType::kError) {
		strncpy(_lastError, message, sizeof(_lastError) - 1);
		_lastError[sizeof(_lastError) - 1] = '\0';
	}

	if (_logger)
		_logger->print(message);

	// Info messages (such as the game starting) as a banner, but not over the launcher
	if (type == LogMessageType::kInfo && !(GUI::GuiManager::hasInstance() && g_gui.isActive()))
		dosBannerShow(message);
}

void OSystem_SDL_DOS::engineInit() {
	OSystem_SDL::engineInit();
	dosOpenMPTEngineInit(ConfMan.get("engineid").c_str());
}

void OSystem_SDL_DOS::quit() {
	leave(0);
}

void OSystem_SDL_DOS::fatalError() {
	leave(1);
}

void OSystem_SDL_DOS::leave(int status) {
	// Clean up and leave through _exit(): exit() would run atexit handlers of unloaded plug-ins
	dosOplSilence();
	#ifdef USE_SDL_NET
	dosNetworkStop();
	#endif
	// (destroy() deletes this object)
	char lastError[sizeof(_lastError)];
	memcpy(lastError, _lastError, sizeof(lastError));
	destroy();
	dosNoMouseDriverReminder();
	if (lastError[0]) {
		fputs(lastError, stderr);
		fflush(stderr);
	}
	fflush(nullptr);
	_exit(status);
}

void OSystem_SDL_DOS::addSysArchivesToSearchSet(Common::SearchSet &s, int priority) {
	// The working directory and DATA inside it, by 8.3 names too
	dosAddDataFolders(s, priority - 1);
}

Common::String OSystem_SDL_DOS::getSystemLanguage() const {
	// From the country set in CONFIG.SYS
	return dosSystemLanguage();
}

Common::Path OSystem_SDL_DOS::getDefaultLogFileName() {
	return Common::Path("scummvm.log");
}

AudioCDManager *OSystem_SDL_DOS::createAudioCDManager() {
	// Audio CDs through MSCDEX, and the tracks as files when the game has them
	return dosCreateAudioCDManager();
}

#endif
