// Modal inputs follow local presentations so gameplay skip patterns cannot change their order.
static const char *ui_modal;
static bool ui_armed;
static Uint64 ui_frame_base, ui_emitted_frame;
static unsigned int ui_step, ui_pause_polls, ui_reader_frames;
static int ui_menu, ui_selection, ui_scroll;
static unsigned int ui_start_speed, ui_start_power;
static unsigned long ui_start_cash;

// Front-end walks drive the title, its menus, Load Game, High Scores and, for save fixtures, the shop. Each screen
// publishes what waits for input; the walk answers it with one key once that screen has been presented.
typedef SDL_Scancode (*FrontKey)(void);
static struct
{
	FrontKey key;         // the active walk
	const char *screen;   // the last published screen, and its page (the shop's menu) and selection
	int page, selection;
	Uint64 polled;        // presentations when it published
	bool ready;           // published since the last key
	bool any;             // waits that publish nothing (text screens, wait_input) get Return
	bool shop, pressed, toggle;
	bool gameplay_key;    // one Return for gameplay, at the game-over banner
	bool pad;             // answer published screens on the first joystick, a virtual gamepad, instead of the keyboard
	SDL_Scancode pad_key; // the key the gamepad holds
	unsigned int keys;
} front;

// Whether a joystick poll has seen the held key: A is fire, B change fire, the D-pad the directions.
static bool front_pad_seen(SDL_Scancode key)
{
	switch (key)
	{
	case SDL_SCANCODE_RETURN: return joystick[0].action[JOY_FIRE];
	case SDL_SCANCODE_ESCAPE: return joystick[0].action[JOY_CHANGE_FIRE];
	case SDL_SCANCODE_DELETE: return joystick[0].action[JOY_SUPERBOMB];
	case SDL_SCANCODE_UP: return joystick[0].direction[0];
	case SDL_SCANCODE_RIGHT: return joystick[0].direction[1];
	case SDL_SCANCODE_DOWN: return joystick[0].direction[2];
	case SDL_SCANCODE_LEFT: return joystick[0].direction[3];
	default: abort();
	}
}

// Holds a walk key on the virtual gamepad: arrows on the D-pad, Return as A, Escape as B, Delete as X;
// SDL_SCANCODE_UNKNOWN releases.
static void front_pad(SDL_Scancode key)
{
	const Uint8 hat = key == SDL_SCANCODE_UP ? SDL_HAT_UP : key == SDL_SCANCODE_DOWN ? SDL_HAT_DOWN :
	                  key == SDL_SCANCODE_LEFT ? SDL_HAT_LEFT : key == SDL_SCANCODE_RIGHT ? SDL_HAT_RIGHT : SDL_HAT_CENTERED;
	if (joysticks < 1 || (key && hat == SDL_HAT_CENTERED && key != SDL_SCANCODE_RETURN && key != SDL_SCANCODE_ESCAPE &&
	                      key != SDL_SCANCODE_DELETE)) abort();
	if (!SDL_SetJoystickVirtualHat(joystick[0].handle, 0, hat) ||
	    !SDL_SetJoystickVirtualButton(joystick[0].handle, 0, key == SDL_SCANCODE_RETURN) ||
	    !SDL_SetJoystickVirtualButton(joystick[0].handle, 1, key == SDL_SCANCODE_ESCAPE) ||
	    !SDL_SetJoystickVirtualButton(joystick[0].handle, 2, key == SDL_SCANCODE_DELETE)) abort();
}

static void front_start(FrontKey key, bool any)
{
	memset(&front, 0, sizeof(front));
	front.key = key;
	front.any = any;
}

static void front_stop(void)
{
	front.key = NULL;
	memset(keysactive, 0, sizeof(keysactive));
	newkey = keydown = false;
}

void dev_harness_screen_poll(const char *screen, int page, int selection)
{
	menu_test_trace(screen, page, selection);
	if (!front.key) return;
	front.screen = screen;
	front.page = page;
	front.selection = selection;
	front.polled = dev_harness_frame_number();
	front.ready = true;
}

static bool front_events(bool clear_new)
{
	// As with SDL input, a press sets newkey until a clearing poll and is released at the next poll.
	if (clear_new) newkey = newmouse = new_text = false;
	if (front.pressed)
	{
		keydown = false;
		memset(keysactive, 0, sizeof(keysactive));
		front.pressed = false;
	}
	// A gamepad press lasts until a joystick poll has seen it.
	if (front.pad_key && front_pad_seen(front.pad_key))
	{
		front_pad(SDL_SCANCODE_UNKNOWN);
		front.pad_key = SDL_SCANCODE_UNKNOWN;
	}
	const Uint64 frame = dev_harness_frame_number();
	SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
	bool walk = false;  // the walk's answer to a published screen, rather than a press for a wait
	if (in_tick || gameplay_clock_running())
	{
		newkey = false;
		if (!front.gameplay_key) return true;
		front.gameplay_key = false;
		key = SDL_SCANCODE_RETURN;
	}
	else if (front.ready)
	{
		if (!clear_new && frame > front.polled)
		{
			const char *screen = front.screen;
			const int page = front.page, selection = front.selection;
			front.ready = false;
			key = front.key();
			walk = true;
			fprintf(stderr, "front: key=%u screen=%s page=%d selection=%d input=%s frame=%llu\n", front.keys++, screen, page,
			        selection, SDL_GetScancodeName(key), (unsigned long long)(frame - 1));
		}
	}
	else if (front.any && !front.shop && (clear_new || (front.toggle = !front.toggle)))
	{
		// Clearing polls (JE_anyButton) always see a press; others every other time, so that waits for a press and
		// waits for a release both end.
		key = SDL_SCANCODE_RETURN;
	}
	if (key == SDL_SCANCODE_UNKNOWN) return true;
	if (front.pad && walk)
	{
		if (front.pad_key) abort();
		front_pad(key);
		front.pad_key = key;
		return true;
	}
	keysactive[key] = true;
	lastkey_scan = key;
	lastkey_mod = 0;
	newkey = keydown = front.pressed = true;
	return true;
}

void dev_harness_modal_begin(const char *name)
{
	if (front.key && !strcmp(name, "shop")) front.shop = true;
	if (!dev_harness_session_active()) return;
	if (ui_modal) abort();
	ui_modal = name;
	ui_armed = false;
	ui_frame_base = ui_emitted_frame = dev_harness_frame_number();
	ui_step = ui_pause_polls = ui_reader_frames = 0;
	ui_menu = ui_selection = ui_scroll = 0;
	ui_start_speed = gameSpeed;
	ui_start_power = player[0].items.weapon[FRONT_WEAPON].power;
	ui_start_cash = player[0].cash;
	extra_modal_begin(name);
	fprintf(stderr, "coverage: begin modal=%s frame=%llu\n", name, (unsigned long long)ui_frame_base);
}

void dev_harness_modal_end(void)
{
	front.shop = false;
	if (!ui_modal) return;
	Uint64 frames = dev_harness_frame_number() - ui_frame_base;
	if (!strcmp(ui_modal, "help") && frames < 3) abort();
	if (!strcmp(ui_modal, "setup") && strcmp(session.menu, "setup-all") && strcmp(session.menu, "controller") &&
	    (ui_step != 7 || gameSpeed != ui_start_speed)) abort();
	if (!strcmp(ui_modal, "pause") && frames < 1) abort();
	if (!strcmp(ui_modal, "shop"))
	{
		const char *recipe = dev_harness_session_menu();
		if (!strcmp(recipe, "shop") &&
		    (ui_step != 14 || player[0].items.weapon[FRONT_WEAPON].power <= ui_start_power || player[0].cash >= ui_start_cash)) abort();
		if (!strcmp(recipe, "datacube") && (ui_reader_frames < 60 || ui_scroll <= 0)) abort();
	}
	extra_modal_end();
	fprintf(stderr, "coverage: end modal=%s frames=%llu inputs=%u cash=%lu power=%u speed=%u reader_frames=%u scroll=%d\n",
	        ui_modal, (unsigned long long)frames, ui_step, player[0].cash,
	        player[0].items.weapon[FRONT_WEAPON].power, gameSpeed, ui_reader_frames, ui_scroll);
	ui_modal = NULL;
	memset(keysactive, 0, sizeof(keysactive));
	newkey = keydown = false;
}

void dev_harness_menu_poll(const char *name, int menu, int selection)
{
	if (front.key)
	{
		if (!strcmp(name, "shop")) dev_harness_screen_poll(name, menu, selection);
		return;
	}
	if (!ui_modal) return;
	if (!ui_armed)
	{
		ui_armed = true;
		ui_emitted_frame = dev_harness_frame_number();
	}
	ui_menu = menu;
	if (!strcmp(name, "datacube"))
		ui_scroll = selection;
	else
		ui_selection = selection;
}

static SDL_Scancode ui_shop_key(void)
{
	const char *recipe = dev_harness_session_menu();
	if (!strcmp(recipe, "map")) return extra_map_key();
	if (!strcmp(recipe, "shop"))
	{
		static const SDL_Scancode keys[] = {
			SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN, SDL_SCANCODE_RETURN,
			SDL_SCANCODE_DOWN, SDL_SCANCODE_RETURN,
			SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT,
			SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN,
			SDL_SCANCODE_ESCAPE, SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN,
			SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN
		};
		static const int menus[] = { 0, 0, 0, 1, 1, 4, 4, 4, 4, 1, 0, 0, 0, 3 };
		if (ui_step >= COUNTOF(keys) || ui_menu != menus[ui_step]) abort();
		return keys[ui_step];
	}
	if (!strcmp(recipe, "datacube"))
	{
		if (ui_step < 2)
		{
			if (ui_menu != (ui_step ? 7 : 0)) abort();
			return SDL_SCANCODE_RETURN;
		}
		if (ui_step < 62)
		{
			if (ui_menu != 8) abort();
			++ui_reader_frames;
			return SDL_SCANCODE_DOWN;
		}
		if (ui_step == 62 || ui_step == 63)
		{
			if (ui_menu != (ui_step == 62 ? 8 : 7)) abort();
			return SDL_SCANCODE_ESCAPE;
		}
	}
	if (ui_menu == 0)
		return ui_selection < 6 ? SDL_SCANCODE_DOWN : SDL_SCANCODE_RETURN;
	if (ui_menu == 3) return SDL_SCANCODE_RETURN;
	abort();
}

bool dev_harness_service_events(bool clear_new)
{
	if (front.key) return front_events(clear_new);
	if (cube_fixture) return fixture_cube_events(clear_new);
	if (i18n_setup_fixture) return fixture_i18n_setup_events(clear_new);
	if (i18n_fixture_input)
	{
		newkey = keydown = true;
		lastkey_scan = SDL_SCANCODE_RETURN;
		return true;
	}

	int handled = extra_service_events(clear_new);
	if (handled >= 0) return handled != 0;
	if (!ui_modal) return false;
	if (clear_new)
	{
		newkey = newmouse = new_text = keydown = mousedown = false;
		memset(keysactive, 0, sizeof(keysactive));
		memset(mouse_pressed, 0, sizeof(mouse_pressed));
	}
	Uint64 frame = dev_harness_frame_number();
	SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
	if (!strcmp(ui_modal, "pause"))
	{
		if (clear_new && ++ui_pause_polls == 3) key = SDL_SCANCODE_SPACE;
	}
	else if (!clear_new && ui_armed && frame > ui_emitted_frame)
	{
		if (!strcmp(ui_modal, "help"))
		{
			if (frame - ui_frame_base >= 3) key = SDL_SCANCODE_SPACE;
		}
		else if (!strcmp(ui_modal, "setup"))
		{
			static const SDL_Scancode keys[] = {
				SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN,
				SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_DOWN,
				SDL_SCANCODE_RETURN
			};
			if (ui_step >= COUNTOF(keys)) abort();
			key = keys[ui_step];
		}
		else if (!strcmp(ui_modal, "shop"))
			key = ui_shop_key();
		ui_emitted_frame = frame;
	}
	if (key != SDL_SCANCODE_UNKNOWN)
	{
		memset(keysactive, 0, sizeof(keysactive));
		keysactive[key] = true;
		lastkey_scan = key;
		lastkey_mod = 0;
		newkey = keydown = true;
		fprintf(stderr, "coverage: input modal=%s step=%u key=%d menu=%d selection=%d\n", ui_modal, ui_step, key, ui_menu, ui_selection);
		++ui_step;
	}
	return true;
}
