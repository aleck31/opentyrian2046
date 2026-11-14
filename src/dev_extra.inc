// Extra session recipes exercise real menus and SDL virtual-controller events.
#include "joystick.h"
#include "loudness.h"

enum { EXTRA_NONE, EXTRA_MAP, EXTRA_SETUP, EXTRA_CONTROLLER, EXTRA_SAVES };
static struct
{
	unsigned int kind, map_stage, map_wait, map_frames, map_destinations;
	unsigned int top_item, picker_stage, volume_step, top_seen, live_visits;
	unsigned int detail_seen, speed_seen, juke_step;
	Uint64 juke_frame_base;
	int menu, selection, picker, picker_selection, picker_count, picker_saved, picker_size;
	int saved_display, saved_music_device;
	unsigned int saved_detail, saved_speed, saved_music_volume, saved_effects_volume;
	bool saved_art, saved_haze, saved_music_disabled, saved_samples_disabled;
	bool top_done, live_done, quit_chosen, juke_started, juke_done, setup_poll_ready;
	unsigned int attaches, detaches, controller_menu_steps;
#ifdef WITH_SDL3
	SDL_JoystickID controller;
#endif
	bool hotplug_pending;
} extra;

static void extra_require(bool condition, const char *message)
{
	if (!condition) input_fail(message);
}

static void extra_key(SDL_Scancode key)
{
	memset(keysactive, 0, sizeof(keysactive));
	keysactive[key] = true;
	lastkey_scan = key;
	lastkey_mod = 0;
	newkey = keydown = true;
	fprintf(stderr, "coverage: input modal=%s step=%u key=%d menu=%d selection=%d\n",
	        ui_modal, ui_step, key, ui_menu, ui_selection);
	++ui_step;
}

#ifdef WITH_SDL3
static void extra_hotplug_check(void)
{
	if (!extra.hotplug_pending) return;
	extra_require(joysticks == (extra.controller ? 1 : 0), "controller event was not processed");
	if (extra.controller)
		extra_require(SDL_GetJoystickID(joystick[0].handle) == extra.controller, "unexpected controller was opened");
	extra.hotplug_pending = false;
}

static void extra_hotplug(bool attach)
{
	extra_hotplug_check();
	if (attach)
	{
		extra_require(!extra.controller, "controller is already attached");
		SDL_VirtualJoystickDesc descriptor;
		SDL_INIT_INTERFACE(&descriptor);
		descriptor.type = SDL_JOYSTICK_TYPE_GAMEPAD;
		descriptor.naxes = 2;
		descriptor.nbuttons = 6;
		descriptor.nhats = 1;
		descriptor.name = "Coverage Controller";
		extra.controller = SDL_AttachVirtualJoystick(&descriptor);
		extra_require(extra.controller != 0, "virtual controller attachment failed");
		++extra.attaches;
	}
	else
	{
		extra_require(extra.controller != 0, "controller is not attached");
		extra_require(SDL_DetachVirtualJoystick(extra.controller), "virtual controller detachment failed");
		extra.controller = 0;
		++extra.detaches;
	}
	extra.hotplug_pending = true;
	fprintf(stderr, "coverage: controller attach=%u detach=%u tick=%llu frame=%llu\n",
	        extra.attaches, extra.detaches, (unsigned long long)tick_number, (unsigned long long)frame_number);
}

static void extra_push_key(SDL_Scancode key)
{
	SDL_Event event = {0};
	event.type = SDL_EVENT_KEY_DOWN;
	event.key.scancode = key;
	event.key.key = SDL_GetKeyFromScancode(key, SDL_KMOD_NONE, false);
	event.key.down = true;
	extra_require(SDL_PushEvent(&event), "controller menu key could not be queued");
	event.type = SDL_EVENT_KEY_UP;
	event.key.down = false;
	extra_require(SDL_PushEvent(&event), "controller menu release could not be queued");
}
#endif

static void extra_save_settings(void)
{
	extra.saved_display = fullscreen_display;
	extra.saved_music_device = music_device;
	extra.saved_art = hd_art_enabled;
	extra.saved_haze = haze_setting;
	extra.saved_detail = processorType;
	extra.saved_speed = gameSpeed;
	extra.saved_music_volume = tyrMusicVolume;
	extra.saved_effects_volume = fxVolume;
	extra.saved_music_disabled = music_disabled;
	extra.saved_samples_disabled = samples_disabled;
}

static void extra_settings_restored(void)
{
	extra_require(fullscreen_display == extra.saved_display && music_device == extra.saved_music_device &&
	              hd_art_enabled == extra.saved_art && haze_setting == extra.saved_haze &&
	              processorType == extra.saved_detail && gameSpeed == extra.saved_speed &&
	              tyrMusicVolume == extra.saved_music_volume && fxVolume == extra.saved_effects_volume &&
	              music_disabled == extra.saved_music_disabled && samples_disabled == extra.saved_samples_disabled,
	              "Setup recipe did not restore its settings");
}

// The top-level Setup walk: Graphics (Display on desktop only), Sound, Jukebox, Done.
enum { SETUP_PICKER_DISPLAY, SETUP_PICKER_ART, SETUP_PICKER_HAZE, SETUP_PICKER_MUSIC_DEVICE, SETUP_VOLUME, SETUP_JUKEBOX, SETUP_DONE };
#if defined(__ANDROID__) || defined(ANDROID)
#define SETUP_GRAPHICS_FIRST 0
#else
#define SETUP_GRAPHICS_FIRST 1
#endif
static const struct { int menu, selection, kind; } extra_setup_items[] = {
#if !defined(__ANDROID__) && !defined(ANDROID)
	{2, 0, SETUP_PICKER_DISPLAY},
#endif
	{2, SETUP_GRAPHICS_FIRST, SETUP_PICKER_ART}, {2, SETUP_GRAPHICS_FIRST + 1, SETUP_PICKER_HAZE}, {2, SETUP_GRAPHICS_FIRST + 2, SETUP_DONE},
	{3, 0, SETUP_VOLUME}, {3, 1, SETUP_VOLUME}, {3, 2, SETUP_PICKER_MUSIC_DEVICE}, {3, 3, SETUP_DONE},
	{1, 2, SETUP_JUKEBOX}, {1, 4, SETUP_DONE},
};
// A front-end walk step moves Down to its selection, then presses its key. An optional step is skipped when another
// screen is shown: the Resume prompt appears only when the mode has a latest save.
typedef struct { const char *screen; int page, selection; SDL_Scancode key; bool optional; } FrontStep;
#define FRONT_STEP(screen, page, selection, key) { screen, page, selection, SDL_SCANCODE_##key, false }
#define FRONT_OPTIONAL(screen, page, selection, key) { screen, page, selection, SDL_SCANCODE_##key, true }

// `menu saves` walks the title before the session's game: each mode through its Resume prompt to the episode and
// difficulty menus and back, Back out of each menu, Load Game's three pages and every High Scores page.
static const FrontStep saves_walk[] = {
	// 1 Player Full Game: New Game at the Resume prompt, every episode, both directions in the difficulty menu.
	FRONT_STEP("title", 0, 0, RETURN), FRONT_STEP("gameplay", 0, 0, RETURN), FRONT_OPTIONAL("resume", 0, 1, RETURN),
	FRONT_STEP("episode", 0, 4, DOWN), FRONT_STEP("episode", 0, 0, RETURN),
	FRONT_STEP("difficulty", 0, 1, UP), FRONT_STEP("difficulty", 0, 0, DOWN), FRONT_STEP("difficulty", 0, 1, ESCAPE),
	// 1 Player Arcade and 2 Player Arcade.
	FRONT_STEP("title", 0, 0, RETURN), FRONT_STEP("gameplay", 0, 1, RETURN), FRONT_OPTIONAL("resume", 0, 1, RETURN),
	FRONT_STEP("episode", 0, 0, RETURN), FRONT_STEP("difficulty", 0, 1, ESCAPE),
	FRONT_STEP("title", 0, 0, RETURN), FRONT_STEP("gameplay", 0, 3, RETURN), FRONT_OPTIONAL("resume", 0, 1, RETURN),
	FRONT_STEP("episode", 0, 0, RETURN), FRONT_STEP("difficulty", 0, 1, ESCAPE),
	// Back out of the Resume prompt (the episode menu when there is none), the mode menu and Timed Battle.
	FRONT_STEP("title", 0, 0, RETURN), FRONT_STEP("gameplay", 0, 0, RETURN),
	FRONT_OPTIONAL("resume", 0, 0, ESCAPE), FRONT_OPTIONAL("episode", 0, 0, ESCAPE),
	FRONT_STEP("title", 0, 0, RETURN), FRONT_STEP("gameplay", 0, 0, ESCAPE),
	FRONT_STEP("title", 0, 0, RETURN), FRONT_STEP("gameplay", 0, 2, RETURN), FRONT_STEP("timed", 0, 0, ESCAPE),
	// Load Game: the 1P, 2P and arcade pages, both directions, then Exit to Main Menu, the last row.
	FRONT_STEP("title", 0, 1, RETURN), FRONT_STEP("load", 0, 0, RIGHT), FRONT_STEP("load", 1, 0, RIGHT),
	FRONT_STEP("load", 2, 0, RIGHT), FRONT_STEP("load", 0, 0, LEFT), FRONT_STEP("load", 2, 11, RETURN),
	// High Scores: five episodes and three timed battles, round to the first page and back, then Back.
	FRONT_STEP("title", 0, 2, RETURN), FRONT_STEP("scores", 0, 0, RIGHT), FRONT_STEP("scores", 1, 0, RIGHT),
	FRONT_STEP("scores", 2, 0, RIGHT), FRONT_STEP("scores", 3, 0, RIGHT), FRONT_STEP("scores", 4, 0, RIGHT),
	FRONT_STEP("scores", 5, 0, RIGHT), FRONT_STEP("scores", 6, 0, RIGHT), FRONT_STEP("scores", 7, 0, RIGHT),
	FRONT_STEP("scores", 0, 0, LEFT), FRONT_STEP("scores", 7, 0, ESCAPE),
	// Back on the title quits it.
	FRONT_STEP("title", 0, 2, ESCAPE),
};
static unsigned int saves_walk_step, saves_walk_moves;

static SDL_Scancode saves_walk_key(void)
{
	while (saves_walk_step < COUNTOF(saves_walk) && saves_walk[saves_walk_step].optional &&
	       strcmp(saves_walk[saves_walk_step].screen, front.screen))
	{
		fprintf(stderr, "front: skip step=%u screen=%s\n", saves_walk_step, saves_walk[saves_walk_step].screen);
		++saves_walk_step;
	}
	extra_require(saves_walk_step < COUNTOF(saves_walk), "extra saves walk input");
	const FrontStep *step = &saves_walk[saves_walk_step];
	extra_require(!strcmp(step->screen, front.screen) && step->page == front.page, "saves walk reached another screen");
	if (front.selection != step->selection)
	{
		extra_require(++saves_walk_moves <= 12, "saves walk cannot reach its selection");
		return SDL_SCANCODE_DOWN;
	}
	saves_walk_moves = 0;
	++saves_walk_step;
	return step->key;
}

static void extra_saves_walk(void)
{
	saves_walk_step = saves_walk_moves = 0;
	fprintf(stderr, "front: begin walk=saves frame=%llu\n", (unsigned long long)frame_number);
	front_start(saves_walk_key, false);
	extra_require(!titleScreen() && saves_walk_step == COUNTOF(saves_walk), "saves walk did not quit the title");
	fprintf(stderr, "front: end walk=saves steps=%u keys=%u frame=%llu\n", saves_walk_step, front.keys,
	        (unsigned long long)frame_number);
	front_stop();
}

static void extra_session_start(void)
{
	memset(&extra, 0, sizeof(extra));
	if (!strcmp(session.menu, "map")) extra.kind = EXTRA_MAP;
	if (!strcmp(session.menu, "setup-all")) extra.kind = EXTRA_SETUP;
	if (!strcmp(session.menu, "controller")) extra.kind = EXTRA_CONTROLLER;
	if (!strcmp(session.menu, "saves")) extra.kind = EXTRA_SAVES;
	if (extra.kind == EXTRA_SETUP)
	{
#ifndef WITH_SDL3
		input_fail("Setup-all requires SDL3");
#endif
		extra_require(processorType >= 1 && processorType <= 4, "Setup-all requires a standard detail setting");
		extra_save_settings();
		dev_harness_modal_begin("setup-all");
		setupMenu();
		dev_harness_modal_end();
	}
	if (extra.kind == EXTRA_CONTROLLER)
	{
#ifdef WITH_SDL3
		if (!ignore_joystick) deinit_joysticks();
		ignore_joystick = false;
		init_joysticks();
		extra_require(!ignore_joystick && joysticks == 0, "controller session requires no hardware controllers");
#else
		input_fail("controller session requires SDL3");
#endif
	}
}

static void extra_tick_begin(void)
{
#ifdef WITH_SDL3
	if (extra.kind != EXTRA_CONTROLLER) return;
	if (tick_number == 200 || tick_number == 600) extra_hotplug(true);
	if (tick_number == 400 || tick_number == 800) extra_hotplug(false);
#endif
}

static void extra_tick_end(void)
{
#ifdef WITH_SDL3
	if (extra.kind == EXTRA_CONTROLLER) extra_hotplug_check();
#endif
	if (tick_number != session.count) return;
	if (extra.kind == EXTRA_MAP)
		extra_require(extra.map_stage == 6 && extra.map_frames >= 90 && extra.map_destinations == 3,
		              "map session did not exercise both destinations");
	if (extra.kind == EXTRA_SETUP)
		extra_require(extra.top_done && extra.live_done && extra.quit_chosen && extra.live_visits == 2 &&
		              reallyEndLevel && playerEndLevel, "Setup session did not complete the real Quit path");
	if (extra.kind == EXTRA_CONTROLLER)
		extra_require(extra.controller_menu_steps == 5 && extra.attaches == 4 && extra.detaches == 4 &&
		              joysticks == 0 && !extra.hotplug_pending, "controller session did not complete all hotplug cycles");
	if (extra.kind == EXTRA_SAVES)
		extra_require(saves_walk_step == COUNTOF(saves_walk), "saves session did not walk the title");
	if (extra.kind != EXTRA_NONE)
		fprintf(stderr, "coverage: extra-end recipe=%s top_items=%x detail=%x speed=%x map_frames=%u destinations=%x attach=%u detach=%u quit=%u\n",
		        session.menu, extra.top_seen, extra.detail_seen, extra.speed_seen, extra.map_frames,
		        extra.map_destinations, extra.attaches, extra.detaches, extra.quit_chosen);
}

static void extra_modal_begin(const char *name)
{
	if (strcmp(name, "setup")) return;
	if (extra.kind == EXTRA_SETUP)
	{
		++extra.live_visits;
		if (extra.live_visits == 1) extra_save_settings();
		extra_require(extra.live_visits <= 2, "extra in-game Setup invocation");
		if (extra.live_visits == 2)
			extra_require(tick_number + 1 == session.count, "Setup Quit must occur on the final tick");
	}
	if (extra.kind == EXTRA_CONTROLLER)
		extra_require(extra.controller_menu_steps == 0, "extra controller menu invocation");
}

static void extra_modal_end(void)
{
	if (extra.kind == EXTRA_SETUP && !strcmp(ui_modal, "setup-all"))
	{
		extra_require(extra.top_item == COUNTOF(extra_setup_items) && extra.top_seen == (1u << COUNTOF(extra_setup_items)) - 1 &&
		              extra.juke_done, "top-level Setup recipe is incomplete");
		extra_settings_restored();
		extra.top_done = true;
	}
	if (extra.kind == EXTRA_SETUP && !strcmp(ui_modal, "setup"))
	{
		if (extra.live_visits == 1)
		{
			extra_require(ui_step == 22 && extra.detail_seen == 0xf && extra.speed_seen == 0x1f,
			              "in-game Setup recipe is incomplete");
			extra_settings_restored();
			extra.live_done = true;
		}
		else
		{
			extra_require(ui_step == 2 && ui_selection == 5, "Setup Quit was not selected");
			extra.quit_chosen = true;
		}
	}
	if (extra.kind == EXTRA_CONTROLLER && !strcmp(ui_modal, "setup"))
	{
#ifdef WITH_SDL3
		extra_hotplug_check();
#endif
		extra_require(extra.controller_menu_steps == 5 && ui_selection == 4 && gameSpeed == ui_start_speed,
		              "controller menu recipe is incomplete");
	}
	if (extra.kind == EXTRA_MAP && !strcmp(ui_modal, "shop"))
		extra_require(extra.map_stage == 6, "map recipe is incomplete");
}

static SDL_Scancode extra_map_key(void)
{
	switch (extra.map_stage)
	{
	case 0:
		extra_require(ui_menu == 0, "map recipe did not start in the story menu");
		if (ui_selection < 6) return SDL_SCANCODE_DOWN;
		extra.map_stage = 1;
		return SDL_SCANCODE_RETURN;
	case 1:
	case 2:
	case 3:
		extra_require(ui_menu == 3 && mapPNum >= 2, "map recipe requires two destinations");
		extra_require(ui_selection == (extra.map_stage == 2 ? 3 : 2), "map destination navigation differs");
		extra.map_destinations |= 1 << (ui_selection - 2);
		++extra.map_frames;
		if (++extra.map_wait <= 30) return SDL_SCANCODE_UNKNOWN;
		extra.map_wait = 0;
		return ++extra.map_stage == 2 ? SDL_SCANCODE_DOWN :
		       extra.map_stage == 3 ? SDL_SCANCODE_UP : SDL_SCANCODE_ESCAPE;
	case 4:
		extra_require(ui_menu == 0 && ui_selection == 6, "map did not return to the story menu");
		extra.map_stage = 5;
		return SDL_SCANCODE_RETURN;
	case 5:
		extra_require(ui_menu == 3 && ui_selection == 2, "map did not reopen its first destination");
		extra.map_stage = 6;
		return SDL_SCANCODE_RETURN;
	default:
		input_fail("extra map input");
	}
}

void dev_harness_setup_poll(int menu, int selection, int picker, int picker_selection, int picker_count)
{
	if (menu_test.mode)
	{
		dev_harness_screen_poll("setup", menu, selection);
		return;
	}
	if (i18n_setup_fixture)
	{
		i18n_setup_menu = menu;
		i18n_setup_selection = selection;
		i18n_setup_picker = picker;
		i18n_setup_value = picker_selection;
		i18n_setup_count = picker_count;
		i18n_setup_ready = true;
		return;
	}
	if (extra.kind != EXTRA_SETUP || !ui_modal || strcmp(ui_modal, "setup-all")) return;
	if (menu == -1)
	{
		extra_require(extra.top_item < COUNTOF(extra_setup_items) && extra_setup_items[extra.top_item].kind == SETUP_JUKEBOX &&
		              !extra.juke_started, "unexpected Jukebox invocation");
		extra.juke_started = true;
		extra.juke_frame_base = frame_number;
	}
	else if (extra.juke_started && !extra.juke_done)
	{
		extra_require(extra.juke_step == 3 && frame_number - extra.juke_frame_base >= 15,
		              "Jukebox did not finish its Quit fade");
		extra.juke_done = true;
		extra.top_seen |= 1 << extra.top_item++;
	}
	dev_harness_menu_poll("setup-all", menu, selection);
	extra.menu = menu;
	extra.selection = selection;
	extra.picker = picker;
	extra.picker_selection = picker_selection;
	extra.picker_count = picker_count;
	// Restart fades poll events before the next menu state is published.
	extra.setup_poll_ready = menu != -1;
}

static int extra_picker_value(unsigned int item)
{
	switch (extra_setup_items[item].kind)
	{
	case SETUP_PICKER_DISPLAY: return fullscreen_display + 1;
	case SETUP_PICKER_ART: return !hd_art_enabled;
	case SETUP_PICKER_HAZE: return !haze_setting;
	case SETUP_PICKER_MUSIC_DEVICE: return music_device;
	default: input_fail("unexpected Setup picker");
	}
}

static int extra_picker_applied_value(void)
{
	return (extra.picker_saved + 1) % extra.picker_size;
}

static SDL_Scancode extra_picker_key(void)
{
	switch (extra.picker_stage)
	{
	case 0:
		extra_require(extra.picker == 0, "Setup picker was already open");
		extra.picker_stage = 1;
		return SDL_SCANCODE_RETURN;
	case 1:
		extra_require(extra.picker != 0 && extra.picker_count > 0, "Setup picker did not open");
		extra.picker_saved = extra.picker_selection;
		extra.picker_size = extra.picker_count;
		extra_require(extra_picker_value(extra.top_item) == extra.picker_saved, "Setup picker selection differs from its setting");
		extra.picker_stage = extra.picker_count > 1 ? 2 : 6;
		return extra.picker_count > 1 ? SDL_SCANCODE_DOWN : SDL_SCANCODE_RETURN;
	case 2:
		extra_require(extra.picker != 0 && extra.picker_selection == (extra.picker_saved + 1) % extra.picker_size,
		              "Setup picker did not move to its next value");
		extra.picker_stage = 3;
		return SDL_SCANCODE_RETURN;
	case 3:
		fprintf(stderr, "coverage: picker-applied item=%u picker=%d saved=%d actual=%d expected=%d\n",
		        extra.top_item, extra.picker, extra.picker_saved, extra_picker_value(extra.top_item), extra_picker_applied_value());
		extra_require(extra.picker == 0 &&
		              extra_picker_value(extra.top_item) == extra_picker_applied_value(),
		              "Setup picker did not apply its value");
		extra.picker_stage = 4;
		return SDL_SCANCODE_RETURN;
	case 4:
		extra_require(extra.picker != 0 && extra.picker_count == extra.picker_size, "Setup picker did not reopen");
		if (extra.picker_selection != extra.picker_saved) return SDL_SCANCODE_UP;
		extra.picker_stage = 6;
		return SDL_SCANCODE_RETURN;
	case 6:
		extra_require(extra.picker == 0 && extra_picker_value(extra.top_item) == extra.picker_saved,
		              "Setup picker did not restore its value");
		extra.top_seen |= 1 << extra.top_item++;
		extra.picker_stage = 0;
		return SDL_SCANCODE_DOWN;
	default:
		input_fail("extra Setup picker input");
	}
}

static SDL_Scancode extra_setup_key(void)
{
	extra_require(extra.top_item < COUNTOF(extra_setup_items), "extra top-level Setup input");
	const int menu = extra_setup_items[extra.top_item].menu, selection = extra_setup_items[extra.top_item].selection;
	const int kind = extra_setup_items[extra.top_item].kind;
	if (extra.menu != menu)
	{
		extra_require(extra.menu == 1 && extra.picker == 0, "unexpected Setup submenu");
		int parent = menu == 2 ? 0 : 1;
		return extra.selection == parent ? SDL_SCANCODE_RETURN : SDL_SCANCODE_DOWN;
	}
	if (extra.selection != selection)
	{
		extra_require(extra.picker == 0, "wrong menu item owns the Setup picker");
		return SDL_SCANCODE_DOWN;
	}
	if (kind <= SETUP_PICKER_MUSIC_DEVICE) return extra_picker_key();
	if (kind == SETUP_VOLUME)
	{
		static const SDL_Scancode keys[] = {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
		                                  SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN};
		if (extra.volume_step < COUNTOF(keys)) return keys[extra.volume_step++];
		extra.top_seen |= 1 << extra.top_item++;
		extra.volume_step = 0;
		return SDL_SCANCODE_DOWN;
	}
	if (kind == SETUP_JUKEBOX) return SDL_SCANCODE_RETURN;
	extra.top_seen |= 1 << extra.top_item++;
	return SDL_SCANCODE_RETURN;
}

static SDL_Scancode extra_live_setup_key(void)
{
	if (extra.live_visits == 2)
	{
		extra_require(ui_step < 2 && ui_selection == (ui_step ? 5 : 0), "Setup Quit navigation differs");
		return ui_step ? SDL_SCANCODE_RETURN : SDL_SCANCODE_UP;
	}
	static const SDL_Scancode keys[] = {
		SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN, SDL_SCANCODE_DOWN,
		SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN, SDL_SCANCODE_DOWN,
		SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_DOWN,
		SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT,
		SDL_SCANCODE_DOWN, SDL_SCANCODE_RETURN
	};
	extra_require(ui_step < COUNTOF(keys), "extra in-game Setup input");
	int selected = ui_step < 5 ? 0 : ui_step < 10 ? 1 : ui_step < 15 ? 2 : ui_step < 21 ? 3 : 4;
	extra_require(ui_selection == selected, "in-game Setup navigation differs");
	if (selected == 2) extra.detail_seen |= 1 << (processorType - 1);
	if (selected == 3) extra.speed_seen |= 1 << (gameSpeed - 1);
	return keys[ui_step];
}

static int extra_service_events(bool clear_new)
{
	if (!ui_modal) return -1;
	if (extra.kind == EXTRA_CONTROLLER && !strcmp(ui_modal, "setup"))
	{
#ifdef WITH_SDL3
		extra_hotplug_check();
		if (clear_new)
		{
			newkey = newmouse = new_text = keydown = mousedown = false;
			memset(keysactive, 0, sizeof(keysactive));
			memset(mouse_pressed, 0, sizeof(mouse_pressed));
		}
		else if (ui_armed && frame_number > ui_emitted_frame)
		{
			unsigned int step = extra.controller_menu_steps;
			extra_require(step < 5 && ui_selection == (int)step, "controller menu navigation differs");
			if (step < 4) extra_hotplug(step % 2 == 0);
			extra_push_key(step < 4 ? SDL_SCANCODE_DOWN : SDL_SCANCODE_RETURN);
			ui_emitted_frame = frame_number;
			++extra.controller_menu_steps;
			++ui_step;
		}
		SDL_PumpEvents();
		SDL_FlushEvents(SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_WHEEL);
		return 0;
#else
		input_fail("controller menu requires SDL3");
#endif
	}
	if (extra.kind != EXTRA_SETUP || (strcmp(ui_modal, "setup-all") && strcmp(ui_modal, "setup"))) return -1;
	if (clear_new)
	{
		newkey = newmouse = new_text = keydown = mousedown = false;
		memset(keysactive, 0, sizeof(keysactive));
		memset(mouse_pressed, 0, sizeof(mouse_pressed));
	}
	SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
	if (extra.menu == -1 && !strcmp(ui_modal, "setup-all"))
	{
		if (clear_new && frame_number > ui_emitted_frame && extra.juke_step < 3)
		{
			static const SDL_Scancode keys[] = {SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_ESCAPE};
			key = keys[extra.juke_step++];
			ui_emitted_frame = frame_number;
		}
	}
	else if (!clear_new && ui_armed && frame_number > ui_emitted_frame &&
	         (strcmp(ui_modal, "setup-all") || extra.setup_poll_ready))
	{
		extra.setup_poll_ready = false;
		key = !strcmp(ui_modal, "setup-all") ? extra_setup_key() : extra_live_setup_key();
		ui_emitted_frame = frame_number;
	}
	if (key != SDL_SCANCODE_UNKNOWN) extra_key(key);
	return 1;
}
