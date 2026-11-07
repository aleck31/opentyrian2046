#ifndef DISPLAY_LIST_H
#define DISPLAY_LIST_H

#include "render.h"

typedef struct RenderCommand RenderCommand;
typedef void (*RenderReplay)(const RenderCommand *);

struct RenderCommand
{
	RenderReplay replay;
	RenderTarget target, source;
	RenderImage image;
	Uint64 order;
	int args[12];
	bool classic_visible;
};

// Gameplay records immutable draws; replay never advances simulation or consumes input.
void display_list_begin_tick(void);
void display_list_finish_tick(void);
void display_list_replay(void);
void display_list_reset(void);
void display_list_suspend(void);
void display_list_resume(void);
// The final game-to-display copy belongs to the replaceable playfield stream.
void display_list_present_scope(bool present);
// Hidden draws retain their original coordinates without changing classic pixels.
void display_list_classic_visible(bool visible);
bool display_list_recording(void);
RenderCommand *display_list_record(RenderReplay replay, SDL_Surface *target, SDL_Surface *source, const int *args, unsigned int count, bool history);
#ifdef OPENTYRIAN_DEV_HARNESS
void display_list_fixture(void);
#endif

#endif
