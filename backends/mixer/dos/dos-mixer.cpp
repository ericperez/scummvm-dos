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

// uclock() gives us a real-time clock for the null device
#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include <stdlib.h>
#include <time.h>
#include <string.h>

#include "backends/mixer/dos/dos-mixer.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/textconsole.h"

DOSMixerManager::DOSMixerManager() :
	MixerManager(),
	_hardware(false), _rate(22050), _writePos(0), _lastTick(0),
	_clock(), _writtenAbs(0), _underruns(0), _underrunFrames(0), _updated(false),
	_irqSeen(0), _irqSeenAt(0), _irqLost(false) {
	memset(_mixBuf, 0, sizeof(_mixBuf));
	memset(_outBuf, 0x80, sizeof(_outBuf));
}

DOSMixerManager::~DOSMixerManager() {
	if (_mixer)
		_mixer->setReady(false);
	_sb.shutdown();
}

void DOSMixerManager::init() {
	// output_rate=11025 halves the cost of mixing and OPL emulation, at the price of treble
	unsigned wanted = 22050;
	if (ConfMan.hasKey("output_rate")) {
		int rate = ConfMan.getInt("output_rate");
		if (rate >= 4000)
			wanted = (unsigned)rate;
	}

	// sb_bits: 8 forces 8-bit mono, 16 insists on SB16 16-bit stereo
	int bits = 0;
	if (ConfMan.hasKey("sb_bits"))
		bits = ConfMan.getInt("sb_bits");

	// sb_irq=false turns off the card's interrupt
	bool useIrq = true;
	if (ConfMan.hasKey("sb_irq"))
		useIrq = ConfMan.getBool("sb_irq");

	_hardware = _sb.init(wanted, bits, useIrq);

	if (_hardware) {
		_rate = _sb.getSampleRate();

		// Start filling a little ahead of wherever the card is by now (it
		// has been playing silence since init() started it)
		dosDmaClockStart(_clock, SoundBlaster::kRingFrames, _rate, UCLOCKS_PER_SEC, _sb.getPlayPosition(), (uint64)uclock());
		_writtenAbs = kResyncMargin;
		_writePos = (_clock.lastPos + kResyncMargin) % SoundBlaster::kRingFrames;
		_sb.setWriteEnd(_writePos);
		if (!_sb.isIrqDriven())
			_sb.startGuard();
	} else {
		_rate = 22050;
		_lastTick = (uint64)uclock();
	}

	_mixer = new Audio::MixerImpl(_rate, true, 1024);
	assert(_mixer);
	_mixer->setReady(true);
}

void DOSMixerManager::logDevice() {
	if (_hardware) {
		debug(1, "DOS audio: Sound Blaster at %x, IRQ %d, DMA %d, HDMA %d, DSP %d.%02d: %u Hz %s, %s",
		        _sb.getBase(), _sb.getIrq(), _sb.getDma(), _sb.getHdma(), _sb.getDspMajor(), _sb.getDspMinor(), _rate,
		        _sb.isStereo16() ? "16-bit stereo" : "8-bit mono",
		        _sb.isIrqDriven() ? "interrupt handler active" : "polled only");
		if (_sb.getError()[0])
			warning("DOS audio: note: %s", _sb.getError());
	} else {
		warning("DOS audio: Sound Blaster not usable (%s), sound is off", _sb.getError());
	}
}

void DOSMixerManager::suspendAudio() {
	_audioSuspended = true;
}

int DOSMixerManager::resumeAudio() {
	if (!_audioSuspended)
		return -2;
	_audioSuspended = false;
	return 0;
}

void DOSMixerManager::produce(unsigned frames, uint8 *out) {
	if (_audioSuspended) {
		memset(out, 0x80, frames); // unsigned 8-bit silence
		return;
	}

	_mixer->mixCallback((byte *)_mixBuf, frames * 4); // 16-bit stereo

	// Nothing playing is the common case: the buffer is all zero, so skip
	// the conversion (three instructions a frame instead of about ten).
	const uint32 *words = (const uint32 *)_mixBuf;
	uint32 any = 0;
	for (unsigned i = 0; i < frames; i++)
		any |= words[i];
	if (!any) {
		memset(out, 0x80, frames);
		return;
	}

	for (unsigned i = 0; i < frames; i++) {
		int mono = ((int)_mixBuf[i * 2] + (int)_mixBuf[i * 2 + 1]) >> 1;
		out[i] = (uint8)((mono >> 8) + 128);
	}
}

void DOSMixerManager::produce16(unsigned frames) {
	if (_audioSuspended) {
		memset(_mixBuf, 0, frames * 4);
		return;
	}

	_mixer->mixCallback((byte *)_mixBuf, frames * 4); // 16-bit stereo, as the card wants it
}

void DOSMixerManager::fallBackToNull(const char *why) {
	warning("DOS audio: %s; carrying on without sound", why);
	_sb.shutdown();
	_hardware = false;
	_lastTick = (uint64)uclock();
}

// The handler keeps old sound from repeating, but only while the card's interrupts arrive
void DOSMixerManager::checkIrq() {
	if (!_sb.isIrqDriven())
		return;

	const unsigned count = _sb.getIrqCount();
	if (count != _irqSeen) {
		_irqSeen = count;
		_irqSeenAt = _clock.played;
		_irqLost = false;
		return;
	}

	// A block is kRingFrames / kBlocks frames: three should have raised three interrupts
	if (_clock.played - _irqSeenAt < 3 * (SoundBlaster::kRingFrames / SoundBlaster::kBlocks))
		return;

	if (!_irqLost)
		warning("DOS audio: the Sound Blaster's interrupts stopped arriving; silencing what it has played on the timer instead");
	_irqLost = true;
	_sb.startGuard();
	_irqSeenAt = _clock.played;
}

void DOSMixerManager::updateHardware() {
	const unsigned size = SoundBlaster::kRingFrames;

	const unsigned pos = _sb.getPlayPosition();

	// How far the card has played since the last call (see dos-dmaclock.h). A card that stops
	// playing would leave speech waiting forever: go on by the clock.
	if (!dosDmaClockPoll(_clock, pos, (uint64)uclock())) {
		fallBackToNull("the Sound Blaster's DMA stopped advancing");
		return;
	}

	checkIrq();

	// The card ran past everything written (the program was busy): restart just ahead of it. Before the first
	// update it was playing the silence init() left while the program started, which does not count.
	if (_writtenAbs < _clock.played) {
		if (_updated) {
			const uint64 behind = _clock.played - _writtenAbs;
			_underruns++;
			_underrunFrames += behind;
			if (_underruns <= 5)
				warning("DOS audio: the program fell behind the sound card by about %u ms; resynchronizing",
				        (unsigned)(behind * 1000 / _rate));
		}

		// Without the interrupt handler working, old sound is still in the ring
		if (!_sb.isIrqDriven() || _irqLost)
			_sb.clearRing();

		_writtenAbs = _clock.played + kResyncMargin;
		_writePos = (pos + kResyncMargin) % size;
		_sb.setWriteEnd(_writePos);
	}
	_updated = true;

	unsigned ahead = (unsigned)(_writtenAbs - _clock.played);

	// Refill in decent-sized pieces: each call to the mixer has a fixed cost
	if (ahead + kMinRefill > kTargetAhead)
		return;

	unsigned need = kTargetAhead - ahead;
	while (need) {
		unsigned chunk = need;
		if (chunk > kChunkFrames)
			chunk = kChunkFrames;
		if (chunk > size - _writePos) // do not wrap inside one write
			chunk = size - _writePos;

		_sb.setWriteEnd((_writePos + chunk) % size);
		if (_sb.isStereo16()) {
			produce16(chunk);
			_sb.writeFrames(_writePos, _mixBuf, chunk);
		} else {
			produce(chunk, _outBuf);
			_sb.writeFrames(_writePos, _outBuf, chunk);
		}

		_writePos = (_writePos + chunk) % size;
		_writtenAbs += chunk;
		need -= chunk;
	}
}

void DOSMixerManager::updateNull() {
	// No card: still run the mixer at the speed real audio would play, so
	// that anything waiting for a sound to finish does not stall or race.
	// After a long stall it does not try to catch up on seconds of audio at once
	uint64 due = dosNullFramesDue(_lastTick, (uint64)uclock(), _rate, UCLOCKS_PER_SEC);
	while (due) {
		unsigned chunk = due > (unsigned)kChunkFrames ? (unsigned)kChunkFrames : (unsigned)due;
		produce(chunk, _outBuf);
		due -= chunk;
	}
}

void DOSMixerManager::logUnderruns() {
	if (_underruns)
		warning("DOS audio: the program fell behind the sound card %u time%s in all, about %u ms",
		        _underruns, _underruns == 1 ? "" : "s", (unsigned)(_underrunFrames * 1000 / _rate));
}

void DOSMixerManager::update() {
	if (!_mixer)
		return;

	if (_hardware)
		updateHardware();
	else
		updateNull();
}
