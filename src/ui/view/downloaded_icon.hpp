#ifndef __UI_VIEW_DOWNLOADED_ICON_HPP__
#define __UI_VIEW_DOWNLOADED_ICON_HPP__

#include <SDL2/SDL.h>

/**
 * The mark of what is on the device: a filled disc with a check cut out of it, in the color of the
 * right value of a row that is selected or not. The surface belongs to the program, and the icon
 * view of a row only reads it.
 */
SDL_Surface* getDownloadedIcon(bool selected);

#endif
