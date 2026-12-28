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

// 32-bit MS-DOS backend (DJGPP, protected mode through a DPMI host)
#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include <dpmi.h>
#include <go32.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "common/scummsys.h"

#if defined(USE_DOS_DRIVER)

#include "common/config-manager.h"
#include "common/debug.h"
#include "common/events.h"
#include "common/fs.h"
#include "common/textconsole.h"

#include "backends/events/default/default-events.h"
#include "backends/events/dos/dos-events.h"
#include "backends/keymapper/hardware-input.h"
#include "backends/keymapper/keymap.h"
#include "backends/log/log.h"
#include "backends/fs/dos/dos-fs-factory.h"
#include "backends/modular-backend.h"
#include "backends/mutex/null/null-mutex.h"
#include "backends/saves/default/default-saves.h"
#include "backends/timer/default/default-timer.h"
#include "base/main.h"
#include "gui/gui-manager.h"

#ifdef DYNAMIC_MODULES
	#include "backends/plugins/dos/dos-plugin-test.h"
	#include "backends/plugins/dos/dos-provider.h"
#endif
#include "backends/audiocd/dos/dos-audiocd.h"
#include "backends/platform/dos/dos-files.h"
#include "backends/graphics/dos/dos-graphics.h"
#include "backends/events/dos/dos-input.h"
#include "backends/platform/dos/dos-backend.h"
#include "backends/events/dos/dos-keyboard.h"
#include "backends/mixer/dos/dos-mixer.h"
#include "backends/platform/dos/dos-memory.h"
#include "backends/platform/dos/dos-mousecheck.h"
#include "backends/platform/dos/dos-openmpt.h"
#include "backends/platform/dos/dos-testing.h"
#ifdef USE_SDL_NET
	#include "backends/platform/dos/dos-net.h"
#endif

/**
 * Testing aid (SCUMMVM_DOS_JOYTEST, with joystick_num set): logs what the keymapper makes of the joystick's
 * events, the left clicks and how far the cursor goes.
 */
class DosJoyTestObserver : public Common::EventObserver {
public:
	DosJoyTestObserver() : _firstX(-1), _farthestX(-1) {}

	bool notifyEvent(const Common::Event &event) override {
		switch (event.type) {
		case Common::EVENT_LBUTTONDOWN:
			warning("JOYTEST: left button down at %d,%d", event.mouse.x, event.mouse.y);
			break;
		case Common::EVENT_LBUTTONUP:
			warning("JOYTEST: left button up at %d,%d", event.mouse.x, event.mouse.y);
			break;
		case Common::EVENT_MOUSEMOVE:
			if (_firstX < 0)
				_firstX = _farthestX = event.mouse.x;
			if (event.mouse.x > _farthestX + 20) {
				_farthestX = event.mouse.x;
				warning("JOYTEST: cursor moved right from %d to %d", _firstX, _farthestX);
			}
			break;
		default:
			break;
		}
		return false;
	}

private:
	int _firstX;    ///< where the first move put the cursor
	int _farthestX; ///< the farthest right logged
};

class OSystem_DOS : public ModularMixerBackend, public ModularGraphicsBackend {
public:
	OSystem_DOS();
	~OSystem_DOS() override;

	void initBackend() override;

	void update(); ///< see dosUpdate()

	Common::MutexInternal *createMutex() override;
	uint32 getMillis(bool skipRecord = false) override;
	void delayMillis(uint msecs) override;
	void updateAudio(); ///< also called by the MIDI driver while it waits (dosPumpAudio())
	void logStartup();  ///< see dosLogStartup()
	void getTimeAndDate(TimeDate &td, bool skipRecord = false) const override;

	void quit() override;
	void fatalError() override;

	void engineInit() override;

	void logMessage(LogMessageType::Type type, const char *message) override;

	void addSysArchivesToSearchSet(Common::SearchSet &s, int priority) override;
	Common::String getSystemLanguage() const override;

	Common::KeymapArray getGlobalKeymaps() override;
	Common::HardwareInputSet *getHardwareInputSet() override;
	bool hasFeature(Feature feature) override;

	/** Give back the screen, the sound card and the interrupts; for leave() and a crash. */
	void releaseHardware();

private:
	void leave(int status); ///< what quit() and fatalError() share
	Common::WriteStream *createLogFile();
	void openLog();

	DOSGraphicsManager *_dosGfx;
	DOSEventSource *_dosEvents;
	DOSMixerManager *_dosMixer;

	bool _selfTestsDone;
	bool _inTimerCallback; ///< the timers are running (checkTimers())

	uclock_t _startClock;
	Backends::Log::Log *_logger;

	// Messages logged before the log file was opened
	Common::String *_earlyLog;

	// Printed again on exit, as errors raised in a graphics mode only go to the log
	char _lastError[512];

	// Testing aid, from SCUMMVM_DOS_CLICKS="seconds:x,y;...": a left click at x,y at each time
	struct ClickStep {
		uint32 ms;
		int x, y;
	};
	enum { kMaxClicks = 16 };
	ClickStep _clicks[kMaxClicks];
	int _clickCount, _clickNext, _clickPhase;
	uint32 _clickAt;

	void parseScriptedClicks(const char *spec);
	void scriptedClicks();

	// Testing aid, from SCUMMVM_DOS_MENU="seconds,seconds...": open the Global Main Menu at each time, or close it
	// (Escape) when it is open
	enum { kMaxMenuSteps = 8 };
	uint32 _menuAtMs[kMaxMenuSteps];
	int _menuCount, _menuNext;
	void scriptedMenu();
	void checkTimers(); ///< not from inside a timer callback

	// Testing aid, from SCUMMVM_DOS_RTL="seconds": return to the launcher at that time
	uint32 _rtlAtMs;
	bool _rtlSent;

	// Testing aid, from SCUMMVM_DOS_QUITAT="seconds": quit at that time
	uint32 _quitAtMs;
	bool _quitSent;

	// Testing aid, from SCUMMVM_DOS_CRASHAT="seconds": abort() at that time
	uint32 _crashAtMs;
};

OSystem_DOS::OSystem_DOS() :
	_dosGfx(nullptr),
	_dosEvents(nullptr),
	_dosMixer(nullptr),
	_selfTestsDone(false),
	_inTimerCallback(false),
	_startClock(0),
	_logger(nullptr),
	_earlyLog(nullptr),
	_clickCount(0), _clickNext(0), _clickPhase(0), _clickAt(0),
	_menuCount(0), _menuNext(0),
	_rtlAtMs(0), _rtlSent(false), _quitAtMs(0), _quitSent(false), _crashAtMs(0) {
	_lastError[0] = '\0';
	_fsFactory = new DOSFilesystemFactory();
}

// The one backend, for the MIDI driver (see dosPumpAudio())
static OSystem_DOS *g_dosSystem = nullptr;

OSystem_DOS::~OSystem_DOS() {
	g_dosSystem = nullptr;
	if (_eventManager && _dosGfx)
		_eventManager->getEventDispatcher()->unregisterObserver(_dosGfx);
	// The event manager polls the event source, so it goes first
	delete _eventManager;
	_eventManager = nullptr;
	delete _dosEvents;
	_dosEvents = nullptr;
	if (_dosMixer)
		_dosMixer->logUnderruns();
	// A run that never got as far as initBackend() (--add, --list-games) still has its log
	openLog();
	delete _logger;
	_logger = nullptr;
}

// As OSystem_SDL::createLogFile(): the "logfile" setting, or scummvm.log
Common::WriteStream *OSystem_DOS::createLogFile() {
	Common::Path logFile("scummvm.log");
	if (ConfMan.hasKey("logfile"))
		logFile = ConfMan.getPath("logfile");
	if (logFile.empty())
		return nullptr;

	Common::FSNode file(logFile);
	return file.createWriteStream(false);
}

// Open the log file (once) and write the early messages to it
void OSystem_DOS::openLog() {
	if (_logger)
		return;

	_logger = new Backends::Log::Log(this);
	if (Common::WriteStream *logFile = createLogFile()) {
		_logger->open(logFile);
		if (_earlyLog)
			_logger->print(_earlyLog->c_str());
	}
	delete _earlyLog;
	_earlyLog = nullptr;
}

// A crash: DJGPP's own handler, which prints the traceback, exits without the atexit handlers, and the sound card
// would go on playing its buffer. Release the hardware first, then let that handler run.
static void dosFatalSignal(int signalNumber) {
	signal(signalNumber, SIG_DFL);
	if (g_dosSystem)
		g_dosSystem->releaseHardware();
	raise(signalNumber);
}

void OSystem_DOS::initBackend() {
	g_dosSystem = this;
	static const int fatalSignals[] = { SIGSEGV, SIGFPE, SIGILL, SIGABRT };
	for (uint index = 0; index < ARRAYSIZE(fatalSignals); index++)
		signal(fatalSignals[index], dosFatalSignal);
	_startClock = uclock();

	openLog();

	// Said now, while the screen is still in text mode, and again on leaving
	dosCheckMouseDriver();

	// The 320x200 menu's bitmap font is distorted when scaled
	ConfMan.registerDefault("gui_disable_fixed_font_scaling", true);
	// The Remastered theme's 8.3 file name
	ConfMan.registerDefault("gui_theme", "scummrem");
	// An empty game port can make the cursor drift: the joystick only when asked for
	ConfMan.registerDefault("joystick_num", -1);

	_dosGfx = new DOSGraphicsManager();

	_timerManager = new DefaultTimerManager();
	_dosEvents = new DOSEventSource(_dosGfx);
	_eventManager = new DefaultEventManager(_dosEvents);
	// The graphics actions of the Graphics keymap (Alt+S)
	_eventManager->getEventDispatcher()->registerObserver(_dosGfx, 10, false);
	_savefileManager = dosCreateSaveFileManager();
	_graphicsManager = _dosGfx;
	_dosMixer = new DOSMixerManager(); // Sound Blaster, or silence without one
	_mixerManager = _dosMixer;
	_mixerManager->init();

	dosKeyboardInit();
	if (ConfMan.getInt("joystick_num") >= 0) {
		if (dosJoystickInit())
			debug(1, "DOS: joystick found on the game port (its stick moves the virtual mouse, buttons A and B click)");
		else
			warning("DOS: joystick_num is set but no joystick answered on the game port");
		// Testing aid: what the keymapper makes of the joystick's events goes to the log
		if (dosTestingAids().joyTest)
			_eventManager->getEventDispatcher()->registerObserver(new DosJoyTestObserver(), 1, true);
	}
	if (const char *clicks = dosTestingAids().clicks)
		parseScriptedClicks(clicks);

	for (const char *menu = dosTestingAids().menu; menu && *menu && _menuCount < kMaxMenuSteps;) {
		char *end;
		const long seconds = strtol(menu, &end, 10);
		if (end == menu)
			break;
		_menuAtMs[_menuCount++] = (uint32)seconds * 1000;
		menu = *end == ',' ? end + 1 : end;
	}

	if (const char *rtl = dosTestingAids().rtl)
		_rtlAtMs = (uint32)atoi(rtl) * 1000;
	if (const char *quit = dosTestingAids().quitAt)
		_quitAtMs = (uint32)atoi(quit) * 1000;
	if (const char *crash = dosTestingAids().crashAt)
		_crashAtMs = (uint32)atoi(crash) * 1000;

	// Audio CDs through MSCDEX, and the tracks as files when the game has them
	_audiocdManager = dosCreateAudioCDManager();

	BaseBackend::initBackend();
}

void OSystem_DOS::updateAudio() {
	_dosMixer->update();
}

// For the MIDI driver, which can wait for a while on the MPU-401
void dosPumpAudio() {
	if (g_dosSystem)
		g_dosSystem->updateAudio();
}

void OSystem_DOS::logStartup() {
	_dosMixer->logDevice();
	#ifdef USE_SDL_NET
	// Warns if there is no TCP/IP stack for the local web server
	dosNetworkAvailable();
	#endif
}

// Called once the screen is in a graphics mode (DOSGraphicsManager): what start-up found goes to the log, not the text screen
void dosLogStartup() {
	if (g_dosSystem)
		g_dosSystem->logStartup();
}

void OSystem_DOS::parseScriptedClicks(const char *spec) {
	while (*spec && _clickCount < kMaxClicks) {
		char *end;
		long sec = strtol(spec, &end, 10);
		if (*end != ':')
			break;
		spec = end + 1;
		long x = strtol(spec, &end, 10);
		if (*end != ',')
			break;
		spec = end + 1;
		long y = strtol(spec, &end, 10);

		_clicks[_clickCount].ms = (uint32)sec * 1000;
		_clicks[_clickCount].x = (int)x;
		_clicks[_clickCount].y = (int)y;
		_clickCount++;

		spec = end;
		if (*spec == ';')
			spec++;
	}
	warning("DOS scripted clicks: %d", _clickCount);
}

// Move the mouse driver's cursor, then press and release the left button
void OSystem_DOS::scriptedClicks() {
	if (_clickNext >= _clickCount)
		return;

	uint32 now = getMillis();
	const ClickStep &c = _clicks[_clickNext];

	if (_clickPhase == 0 && now >= c.ms) {
		dosMouseSetPosition(c.x, c.y);
		_clickPhase = 1;
		_clickAt = now + 300;
	} else if (_clickPhase == 1 && now >= _clickAt) {
		Common::Event ev;
		int gx, gy;
		_dosGfx->getGameMouse(gx, gy);
		ev.type = Common::EVENT_LBUTTONDOWN;
		ev.mouse.x = gx;
		ev.mouse.y = gy;
		getEventManager()->pushEvent(ev);
		warning("DOS scripted click %d at %d,%d (game %d,%d)", _clickNext + 1, c.x, c.y, gx, gy);
		_clickPhase = 2;
		_clickAt = now + 150;
	} else if (_clickPhase == 2 && now >= _clickAt) {
		Common::Event ev;
		int gx, gy;
		_dosGfx->getGameMouse(gx, gy);
		ev.type = Common::EVENT_LBUTTONUP;
		ev.mouse.x = gx;
		ev.mouse.y = gy;
		getEventManager()->pushEvent(ev);
		_clickPhase = 0;
		_clickNext++;
	}
}

void OSystem_DOS::scriptedMenu() {
	if (_menuNext >= _menuCount || getMillis() < _menuAtMs[_menuNext])
		return;

	_menuNext++;
	Common::Event ev;
	if (_dosGfx->isOverlayVisible()) {
		ev.type = Common::EVENT_KEYDOWN;
		ev.kbd = Common::KeyState(Common::KEYCODE_ESCAPE, Common::ASCII_ESCAPE);
		getEventManager()->pushEvent(ev);
		ev.type = Common::EVENT_KEYUP;
		warning("DOS test: closing the menu");
	} else {
		ev.type = Common::EVENT_MAINMENU;
		warning("DOS test: opening the Global Main Menu");
	}
	getEventManager()->pushEvent(ev);
}

void OSystem_DOS::update() {
	if (!_selfTestsDone) {
		_selfTestsDone = true;
		if (dosTestingAids().kbdTest)
			dosKeyboardSelfTest();
		if (const char *cdMode = dosTestingAids().cdTest)
			dosCdSelfTest(cdMode);
		if (dosTestingAids().features)
			dosLogFeatures();
		if (dosTestingAids().driveTest)
			dosDriveSelfTest();
		#ifdef DYNAMIC_MODULES
		if (const char *engines = dosTestingAids().pluginTest)
			dosPluginSelfTest(engines);
		#endif

		// Testing aid: quit at the first event, after any self-tests
		if (dosTestingAids().testExit) {
			Common::Event quit;
			quit.type = Common::EVENT_QUIT;
			getEventManager()->pushEvent(quit);
			// Free memory, for tests/check-plugin-ram.sh
			warning("DOS test: the program is running (its first event): leaving; free memory %lu KB, free virtual memory %lu KB",
			        (unsigned long)(_go32_dpmi_remaining_physical_memory() / 1024),
			        (unsigned long)(_go32_dpmi_remaining_virtual_memory() / 1024));
		}
	}

	if (_rtlAtMs && !_rtlSent && getMillis() >= _rtlAtMs) {
		_rtlSent = true;
		Common::Event ev;
		ev.type = Common::EVENT_RETURN_TO_LAUNCHER;
		getEventManager()->pushEvent(ev);
		warning("DOS test: returning to the launcher");
	}
	if (_quitAtMs && !_quitSent && getMillis() >= _quitAtMs) {
		_quitSent = true;
		Common::Event ev;
		ev.type = Common::EVENT_QUIT;
		getEventManager()->pushEvent(ev);
		warning("DOS test: quitting; free memory %lu KB, free virtual memory %lu KB",
		        (unsigned long)(_go32_dpmi_remaining_physical_memory() / 1024),
		        (unsigned long)(_go32_dpmi_remaining_virtual_memory() / 1024));
	}
	if (_crashAtMs && getMillis() >= _crashAtMs) {
		warning("DOS test: crashing");
		abort();
	}
	checkTimers();
	updateAudio();
	scriptedClicks();
	scriptedMenu();
}

void OSystem_DOS::checkTimers() {
	// avoid a recursion loop if a timer callback decides to call OSystem::delayMillis()
	if (_inTimerCallback || !_timerManager)
		return;
	_inTimerCallback = true;
	((DefaultTimerManager *)_timerManager)->checkTimers();
	_inTimerCallback = false;
}

// For DOSEventSource, at each poll of the events
void dosUpdate() {
	if (g_dosSystem)
		g_dosSystem->update();
}

Common::MutexInternal *OSystem_DOS::createMutex() {
	return new NullMutexInternal();
}

uint32 OSystem_DOS::getMillis(bool skipRecord) {
	// uclock() counts ticks of the 1.19318 MHz timer chip
	uclock_t elapsed = uclock() - _startClock;
	return (uint32)((elapsed * 1000) / UCLOCKS_PER_SEC);
}

void OSystem_DOS::delayMillis(uint msecs) {
	if (!msecs)
		return;

	uint32 end = getMillis() + msecs;
	uint32 now;
	do {
		// Nothing else feeds the sound card while the engine waits
		updateAudio();

		// Timers drive the FM music, so keep them running while we wait
		checkTimers();

		now = getMillis();

		// Yield only for long waits: __dpmi_yield() can sleep for a whole 55 ms timer tick
		if (now < end && end - now > 80)
			__dpmi_yield();
	} while (now < end);
}

void OSystem_DOS::getTimeAndDate(TimeDate &td, bool skipRecord) const {
	time_t curTime = time(0);
	struct tm t = *localtime(&curTime);
	td.tm_sec = t.tm_sec;
	td.tm_min = t.tm_min;
	td.tm_hour = t.tm_hour;
	td.tm_mday = t.tm_mday;
	td.tm_mon = t.tm_mon;
	td.tm_year = t.tm_year;
	td.tm_wday = t.tm_wday;
}

void dosSoundBlasterShutdown();
void dosSoundBlasterSilence();

void OSystem_DOS::engineInit() {
	dosOpenMPTEngineInit(ConfMan.get("engineid").c_str());
}

void OSystem_DOS::quit() {
	leave(0);
}

void OSystem_DOS::fatalError() {
	leave(1);
}

void OSystem_DOS::releaseHardware() {
	if (_dosGfx)
		_dosGfx->restoreTextMode();
	dosCdShutdown();
	dosSoundBlasterShutdown();
	dosOplSilence();
	dosKeyboardRemove();
	#ifdef USE_SDL_NET
	dosNetworkStop();
	#endif
}

void OSystem_DOS::leave(int status) {
	// Clean up and leave through _exit(): exit() would run atexit handlers of unloaded plug-ins
	if (_dosMixer)
		_dosMixer->logUnderruns();
	releaseHardware();
	openLog();
	delete _logger;
	_logger = nullptr;
	dosNoMouseDriverReminder();
	if (_lastError[0]) {
		fputs(_lastError, stderr);
		fflush(stderr);
	}
	fflush(nullptr);
	_exit(status);
}

void OSystem_DOS::logMessage(LogMessageType::Type type, const char *message) {
	// Text printed in a graphics mode shows as garbage
	const bool graphics = _dosGfx && _dosGfx->isGraphicsMode();

	if (graphics && type == LogMessageType::kError) {
		strncpy(_lastError, message, sizeof(_lastError) - 1);
		_lastError[sizeof(_lastError) - 1] = '\0';
	}

	// Every message goes to the log file (once it is open)
	if (_logger) {
		_logger->print(message);
	} else {
		if (!_earlyLog)
			_earlyLog = new Common::String();
		if (_earlyLog->size() < 65536)
			*_earlyLog += message;
	}

	if (graphics) {
		// Info messages (such as the game starting) as a banner, but not over the launcher
		if (type == LogMessageType::kInfo && _dosGfx && !(GUI::GuiManager::hasInstance() && g_gui.isActive()))
			_dosGfx->showBanner(message);
		return;
	}

	FILE *output = (type == LogMessageType::kInfo || type == LogMessageType::kDebug) ? stdout : stderr;
	fputs(message, output);
	fflush(output);
}

void OSystem_DOS::addSysArchivesToSearchSet(Common::SearchSet &s, int priority) {
	// The working directory and DATA inside it, by 8.3 names too
	dosAddDataFolders(s, priority - 1);
}

Common::String OSystem_DOS::getSystemLanguage() const {
	// From the country set in CONFIG.SYS
	return dosSystemLanguage();
}

// As OSystem_SDL::getGlobalKeymaps(): the global keymaps, and the graphics manager's
Common::KeymapArray OSystem_DOS::getGlobalKeymaps() {
	Common::KeymapArray globalMaps = BaseBackend::getGlobalKeymaps();
	globalMaps.push_back(_dosGfx->getKeymap());
	return globalMaps;
}

// As OSystem_SDL::getHardwareInputSet(): the mouse and the keyboard (the game port moves the cursor itself)
Common::HardwareInputSet *OSystem_DOS::getHardwareInputSet() {
	using namespace Common;

	CompositeHardwareInputSet *inputSet = new CompositeHardwareInputSet();
	inputSet->addHardwareInputSet(new MouseHardwareInputSet(defaultMouseButtons));
	inputSet->addHardwareInputSet(new KeyboardHardwareInputSet(defaultKeys, defaultModifiers));
	if (dosJoystickPresent())
		inputSet->addHardwareInputSet(new JoystickHardwareInputSet(defaultJoystickButtons, defaultJoystickAxes));
	return inputSet;
}

// As OSystem_SDL::hasFeature(): the joystick settings (dead zone, cursor speed) while there is a joystick
bool OSystem_DOS::hasFeature(Feature feature) {
	if (feature == kFeatureJoystickDeadzone || feature == kFeatureKbdMouseSpeed)
		return dosJoystickPresent();
	return ModularGraphicsBackend::hasFeature(feature);
}

int main(int argc, char *argv[]) {
	// Before anything else: a crash may have left the Sound Blaster playing
	dosSoundBlasterSilence();
	dosReserveMemory();

	g_system = new OSystem_DOS();
	assert(g_system);

	#ifdef DYNAMIC_MODULES
	// Engines are DXE3 plug-ins in the PLUGINS folder
	PluginManager::instance().addPluginProvider(new DOSPluginProvider());
	#endif

	// Invoke the actual ScummVM main entry point:
	int res = scummvm_main(argc, argv);
	g_system->destroy();

	// Leaving the launcher comes here rather than through OSystem_DOS::quit()
	dosNoMouseDriverReminder();

	return res;
}

#endif /* USE_DOS_DRIVER */
