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

#ifndef BACKENDS_GRAPHICS_DOSSDL_H
#define BACKENDS_GRAPHICS_DOSSDL_H

#include "backends/graphics/surfacesdl/surfacesdl-graphics.h"

#include "common/str-array.h"

struct DosModeSize;

/**
 * The SDL3 graphics manager of the DOS port. There is no renderer: the window's surface is the screen, in a
 * VESA mode chosen for the screen's size, always full screen and drawn 1:1 in the middle of it.
 */
class DOSSdlGraphicsManager : public SurfaceSdlGraphicsManager {
public:
	DOSSdlGraphicsManager(SdlEventSource *sdlEventSource, SdlWindow *window);

	bool hasFeature(OSystem::Feature f) const override;
	void setFeatureState(OSystem::Feature f, bool enable) override;

	int getDefaultStretchMode() const override;
	bool setStretchMode(int mode) override;
	bool setRotationMode(Common::RotationMode rotation) override;

	OSystem::TransactionError endGFXTransaction() override;

	void copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) override;
	void unlockScreen() override;

	Common::String getScreenshotFileName(const Common::String &target, uint screenshotNumber, const char *extension) const override;

	/**
	 * Show a message (such as the game that is starting) in the card's BIOS font, until the game draws or the
	 * video mode changes.
	 */
	void showBanner(const char *text);

protected:
	void getDefaultResolution(uint &w, uint &h) override;
	void internUpdateScreen() override;
	SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags) override;
	void SDL_UpdateRects(SDL_Surface *screen, int numrects, SDL_Rect *rects) override;

private:
	/**
	 * The launcher's resolution, picked as DOSGraphicsManager::chooseGuiMode() does (same settings and
	 * limits), from the modes the screen can use. Decided once.
	 *
	 * @return false to keep the launcher at 320x200 (shown at 640x480)
	 */
	bool getGuiResolution(uint &width, uint &height);

	/**
	 * The scale factor for a screen of this size, no larger than the one asked for: the largest at which a
	 * video mode holds it (see dosFitScaleFactor()). The launcher is always 1x, at its own resolution.
	 */
	int getFittingScaleFactor(int width, int height, bool aspect, int factor);

	/**
	 * Set the video mode for a screen of this size (see dosChooseScreenMode()), rather than the one SDL's DOS
	 * driver would take.
	 *
	 * @param modeWidth, modeHeight  the size of the mode chosen, 0 if there is none
	 * @param modeFormat             its pixel format, SDL_PIXELFORMAT_UNKNOWN if there is none
	 * @return true if the mode was set; false if no mode holds the screen or setting it failed
	 */
	bool chooseVideoMode(int width, int height, int &modeWidth, int &modeHeight, SDL_PixelFormat &modeFormat);

	/**
	 * How well a video mode's pixel format suits the screen (see DosScreenMode): -1 if it is unusable, as
	 * the scalers and the launcher draw in 16 or 32 bits only, or if the monitor or the video memory cannot
	 * take it.
	 */
	int rankScreenMode(const SDL_DisplayMode *mode);

	/** Whether the monitor (when its size is known) and the card's video memory can take a video mode. */
	bool screenModeFits(const SDL_DisplayMode *mode);

	/**
	 * The sizes of the video modes the screen can use (16 or 32 bits), each once.
	 *
	 * @return how many were written to sizes
	 */
	int getScreenModeSizes(DosModeSize *sizes, int maxCount);

	/** Draw the banner, if there is one, into a surface. @return true if it is there to be shown */
	bool drawBanner(SDL_Surface *surface);

	/** Remove the banner, clearing the window's surface around a smaller screen. @return true if there was one */
	bool eraseBanner();

	/** Log what choosing the launcher's resolution found, once the screen is in a graphics mode. */
	void logStartupNotes();

	/** The screen is a centered view of the window's surface, at this position */
	int _viewX, _viewY;
	bool _updateWarned; ///< A failure to send the surface to video memory has been logged

	char _banner[256]; ///< The banner's text as logged, empty if there is none
	bool _bannerBlank; ///< Shown before the game started: the rest of the screen is black

	long _videoMemory;        ///< The card's video memory in bytes (0 if it does not say)
	bool _videoMemoryKnown;   ///< _videoMemory has been asked for
	bool _modeRefusalLogged;  ///< A video mode was refused for the monitor or the video memory

	bool _guiChosen, _guiValid;
	uint _guiWidth, _guiHeight;
	Common::StringArray _guiNotes;    ///< What choosing the launcher's resolution found, as debug messages
	Common::StringArray _guiWarnings; ///< What went wrong, as warnings
	bool _startupLogged;
};

#endif /* BACKENDS_GRAPHICS_DOSSDL_H */
