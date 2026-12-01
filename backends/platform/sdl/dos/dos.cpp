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

#include "backends/fs/dos/dos-fs-factory.h"
#include "backends/events/sdl/sdl-events.h"
#include "backends/graphics/dossdl/dossdl-graphics.h"
#include "backends/audiocd/dos/dos-audiocd.h"
#include "backends/platform/dos/dos-files.h"
#include "backends/platform/dos/dos-backend.h"
#include "backends/platform/dos/dos-mouse.h"
#include "backends/platform/dos/dos-net.h"
#include "backends/platform/dos/dos-openmpt.h"
#include "backends/platform/sdl/dos/dos.h"
#include "backends/platform/sdl/sdl-sys.h"
#include "backends/saves/default/default-saves.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "common/fs.h"
#include "common/str-array.h"
#include "engines/engine.h"
#include "graphics/paletteman.h"
#include "graphics/scalerplugin.h"
#include "gui/gui-manager.h"
#ifdef USE_PNG
	#include "image/png.h"
#else
	#include "image/bmp.h"
#endif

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

// The MIDI driver calls this while it waits on the MPU-401. SDL's DOS threads
// are cooperative and the sound card is fed from one of them, so give it a turn.
void dosPumpAudio() {
	SDL_Delay(0);
}

// Called once the screen is in a graphics mode (DOSSdlGraphicsManager): what start-up found goes to the log, not
// the text screen
void dosLogStartup() {
	#ifdef USE_SDL_NET
	// Warns if there is no TCP/IP stack for the local web server
	dosNetworkAvailable();
	#endif
}

OSystem_SDL_DOS::OSystem_SDL_DOS() :
	_shotEveryMs(0), _shotsTaken(0), _shotAtMs(0), _saveShotEveryMs(0), _saveShotAtMs(0), _rtlAtMs(0), _rtlSent(false), _quitAtMs(0), _quitSent(false),
	_earlyLogDone(false) {
	_lastError[0] = '\0';
	_fsFactory = new DOSFilesystemFactory();
}

// SDL's own messages go through logMessage(): stderr would be drawn over the graphics
static void SDLCALL dosSdlLog(void *userdata, int category, SDL_LogPriority priority, const char *message) {
	const LogMessageType::Type type = priority >= SDL_LOG_PRIORITY_ERROR ? LogMessageType::kError :
	                                  priority >= SDL_LOG_PRIORITY_WARN ? LogMessageType::kWarning : LogMessageType::kDebug;
	g_system->logMessage(type, (Common::String("SDL: ") + message + "\n").c_str());
}

/**
 * Self-test (SCUMMVM_DOS_PALTEST=1): a palette update of a few colors, such as a SCUMM game makes every
 * frame, must leave the other colors on the screen as they were. Logs "PALTEST: OK" or "PALTEST: FAILED".
 *
 * @param gfx  the graphics manager, whose screenshot (the screen after the palette) is checked
 */
static void dosPaletteSelfTest(SdlGraphicsManager *gfx) {
	enum {
		kColor = 200,       // what the screen is filled with
		kUpdated = 16,      // the colors updated afterwards: 0 to 15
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
	g_system->fillScreen(kColor);
	g_system->updateScreen();

	// Colors 0 to 15 change; color kColor does not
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
	const byte *want = palette + kColor * 3;
	if (ABS(r - want[0]) > kTolerance || ABS(g - want[1]) > kTolerance || ABS(b - want[2]) > kTolerance)
		warning("PALTEST: FAILED: color %d is %d,%d,%d on the screen after colors 0-%d changed, not %d,%d,%d",
		        kColor, r, g, b, kUpdated - 1, want[0], want[1], want[2]);
	else
		warning("PALTEST: OK color %d is %d,%d,%d on the screen after colors 0-%d changed", kColor, r, g, b, kUpdated - 1);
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

	// The window's surface is the screen, in a VESA mode chosen for it (the settings it reads are brought up
	// to date first, as OSystem_SDL::initBackend() does for the graphics manager it makes)
	ScalerMan.updateOldSettings();
	if (!_graphicsManager)
		_graphicsManager = new DOSSdlGraphicsManager(_eventSource, _window);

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
	if (getenv("SCUMMVM_DOS_FEATURES"))
		dosLogFeatures();
	if (getenv("SCUMMVM_DOS_DRIVETEST"))
		dosDriveSelfTest();
}

bool OSystem_SDL_DOS::hasFeature(Feature feature) {
	// SDL's DOS driver has no system clipboard, no browser to open URLs with and no window to iconify: the
	// features the own backend reports, where the hardware is the same
	if (feature == kFeatureClipboardSupport || feature == kFeatureOpenUrl || feature == kFeatureIconifyWindow)
		return false;

	return OSystem_SDL::hasFeature(feature);
}

// The clipboard of the program itself, as in the own backend (OSystem's): text copied in one of ScummVM's text fields
// can be pasted in another, and nothing else is reached
bool OSystem_SDL_DOS::hasTextInClipboard() {
	return OSystem::hasTextInClipboard();
}

Common::U32String OSystem_SDL_DOS::getTextFromClipboard() {
	return OSystem::getTextFromClipboard();
}

bool OSystem_SDL_DOS::setTextInClipboard(const Common::U32String &text) {
	return OSystem::setTextInClipboard(text);
}

// No browser: a link (in the Help dialog, for one) opens nothing, as in the own backend
bool OSystem_SDL_DOS::openUrl(const Common::String &url) {
	return false;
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
	if (type == LogMessageType::kInfo && !(GUI::GuiManager::hasInstance() && g_gui.isActive())) {
		if (DOSSdlGraphicsManager *graphicsManager = dynamic_cast<DOSSdlGraphicsManager *>(_graphicsManager))
			graphicsManager->showBanner(message);
	}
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
