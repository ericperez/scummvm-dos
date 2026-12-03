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

#ifndef BACKEND_EVENTS_DOSSDL_H
#define BACKEND_EVENTS_DOSSDL_H

#include "common/events.h"

/**
 * Event source for SDL's DOS driver: gives SDL's cooperative sound thread a few
 * turns each time the wrapped source is polled.
 */
class DOSAudioPumpEventSource : public Common::EventSource {
public:
	DOSAudioPumpEventSource(Common::EventSource *source);

	bool pollEvent(Common::Event &event) override;
	bool allowMapping() const override;

private:
	// Plus the poll's own turn: SDL's ring holds four buffers
	enum {
		kAudioTurns = 3
	};

	Common::EventSource *_source;
};

#endif
