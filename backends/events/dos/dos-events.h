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


#ifndef BACKENDS_EVENTS_DOS_EVENTS_H
#define BACKENDS_EVENTS_DOS_EVENTS_H

#include "common/events.h"

class DOSGraphicsManager;

/**
 * The events of the dos backend: the mouse driver, the keyboard (IRQ 1) and the game port joystick, queued as
 * ScummVM events with the mouse in game coordinates.
 */
class DOSEventSource : public Common::EventSource {
public:
	DOSEventSource(DOSGraphicsManager *graphicsManager);

	bool pollEvent(Common::Event &event) override;

private:
	enum {
		kQueueSize = 32
	};

	void pushEvent(const Common::Event &event);
	void pollInput();

	DOSGraphicsManager *_graphicsManager;

	Common::Event _queue[kQueueSize];
	int _queueHead;
	int _queueCount;

	int _mouseX;
	int _mouseY;
	int _mouseButtons;

	int _lastScreenID;
};

#endif
