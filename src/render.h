#ifndef RENDER_H
#define RENDER_H

#include "opentyr.h"

enum { CLASSIC_UI_WIDTH = 320, CLASSIC_UI_HEIGHT = 200 };

typedef struct
{
	int ui_width, ui_height;
	SDL_Rect view;
	SDL_Rect viewport;
	int scale;
	SDL_Surface *display, *game, *scratch, *presentation;
} RenderContext;

extern RenderContext render_context;

SDL_Surface *render_create_surface(int width, int height);
void render_expand(SDL_Surface *destination, const SDL_Surface *source);

#endif
