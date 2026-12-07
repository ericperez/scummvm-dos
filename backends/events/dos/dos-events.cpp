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


#include "common/scummsys.h"

#include "backends/events/dos/dos-events.h"
#include "backends/events/dos/dos-input.h"
#include "backends/graphics/dos/dos-graphics.h"
#include "backends/platform/dos/dos-backend.h"
#include "common/system.h"

DOSEventSource::DOSEventSource(DOSGraphicsManager *graphicsManager) :
	_graphicsManager(graphicsManager),
	_queueHead(0), _queueCount(0),
	_mouseX(-1), _mouseY(-1), _mouseButtons(0),
	_lastScreenID(0) {
}

bool DOSEventSource::pollEvent(Common::Event &event) {
	// Timers, sound and the backend's testing aids
	dosUpdate();

	// If the screen changed, send an Common::EVENT_SCREEN_CHANGED
	const int screenID = g_system->getScreenChangeID();
	if (screenID != _lastScreenID) {
		_lastScreenID = screenID;
		event.type = Common::EVENT_SCREEN_CHANGED;
		return true;
	}

	if (_queueCount == 0)
		pollInput();

	if (_queueCount == 0)
		return false;

	event = _queue[_queueHead];
	_queueHead = (_queueHead + 1) % kQueueSize;
	_queueCount--;
	return true;
}

void DOSEventSource::pushEvent(const Common::Event &event) {
	if (_queueCount >= kQueueSize)
		return;
	_queue[(_queueHead + _queueCount) % kQueueSize] = event;
	_queueCount++;
}

void DOSEventSource::pollInput() {
	// Mouse: report moves and button changes
	int x = _mouseX, y = _mouseY, buttons = 0;
	int pressed[3], released[3];

	// The joystick: ScummVM's joystick events, which the keymapper's virtual mouse turns into cursor moves
	Common::Event joyEvents[kDosJoyMaxEvents];
	const int joyEventCount = dosJoystickUpdate(g_system->getMillis(), joyEvents);
	for (int index = 0; index < joyEventCount; index++)
		pushEvent(joyEvents[index]);

	dosMousePoll(x, y, buttons, pressed, released);

	if (x != _mouseX || y != _mouseY) {
		int dx = (_mouseX < 0) ? 0 : x - _mouseX;
		int dy = (_mouseY < 0) ? 0 : y - _mouseY;
		_mouseX = x;
		_mouseY = y;
		_graphicsManager->setHostMouse(x, y);

		Common::Event ev;
		ev.type = Common::EVENT_MOUSEMOVE;
		int gx, gy;
		_graphicsManager->getGameMouse(gx, gy);
		ev.mouse.x = gx;
		ev.mouse.y = gy;
		ev.relMouse.x = dx;
		ev.relMouse.y = dy;
		pushEvent(ev);
	}

	static const struct {
		int mask;
		Common::EventType down, up;
	} buttonMap[] = {
		{ 1, Common::EVENT_LBUTTONDOWN, Common::EVENT_LBUTTONUP },
		{ 2, Common::EVENT_RBUTTONDOWN, Common::EVENT_RBUTTONUP },
		{ 4, Common::EVENT_MBUTTONDOWN, Common::EVENT_MBUTTONUP }
	};

	for (int i = 0; i < 3; i++) {
		bool now = (buttons & buttonMap[i].mask) != 0;
		bool before = (_mouseButtons & buttonMap[i].mask) != 0;

		Common::Event ev;
		int gx, gy;
		_graphicsManager->getGameMouse(gx, gy);
		ev.mouse.x = gx;
		ev.mouse.y = gy;

		if (now != before) {
			ev.type = now ? buttonMap[i].down : buttonMap[i].up;
			pushEvent(ev);
		} else if (!now && pressed[i] > 0) {
			// A whole click (down and up) happened between two polls
			ev.type = buttonMap[i].down;
			pushEvent(ev);
			ev.type = buttonMap[i].up;
			pushEvent(ev);
		}
	}
	_mouseButtons = buttons;

	// The wheel, if the mouse driver has one (a few clicks at most per poll)
	int wheel = dosMouseTakeWheel();
	for (int n = 0; wheel != 0 && n < 8; n++) {
		Common::Event ev;
		ev.type = (wheel > 0) ? Common::EVENT_WHEELUP : Common::EVENT_WHEELDOWN;
		int gx, gy;
		_graphicsManager->getGameMouse(gx, gy);
		ev.mouse.x = gx;
		ev.mouse.y = gy;
		pushEvent(ev);
		wheel += (wheel > 0) ? -1 : 1;
	}


	// Keyboard; keys that don't fit in the queue wait in the keyboard buffer
	DosKey key;
	while (_queueCount < kQueueSize - 2 && dosKeyboardNextKey(key)) {
		Common::Event ev;
		ev.type = key.pressed ? Common::EVENT_KEYDOWN : Common::EVENT_KEYUP;
		ev.kbd = key.state;
		ev.kbdRepeat = key.repeat;
		pushEvent(ev);
	}
}
