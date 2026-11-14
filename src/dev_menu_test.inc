// OPENTYRIAN_MENU_TEST walks the title to Setup -> Graphics and back, tracing each screen it answers as
// `menu-test: SCREEN PAGE SELECTION` (Setup's page is its menu). `keys` answers with the keyboard, `gamepad` with a
// virtual gamepad's D-pad, A and B, and `trace` answers nothing, for input from outside such as adb key events.
static struct
{
	const char *mode;
	unsigned int step, moves;
} menu_test;

// Each step moves Down to its selection, then presses its key.
static const struct { const char *screen; int page, selection; SDL_Scancode key; } menu_test_walk[] = {
	{ "title", 0, 4, SDL_SCANCODE_RETURN },  // Setup
	{ "setup", 1, 0, SDL_SCANCODE_RETURN },  // Graphics...
	{ "setup", 2, 2, SDL_SCANCODE_UP },
	{ "setup", 2, 1, SDL_SCANCODE_ESCAPE },
	{ "setup", 1, 1, SDL_SCANCODE_ESCAPE },
	{ "title", 0, 4, SDL_SCANCODE_ESCAPE },  // Back on the title quits.
};

static void menu_test_trace(const char *screen, int page, int selection)
{
	if (menu_test.mode)
		SDL_Log("menu-test: %s %d %d", screen, page, selection);
}

// An Xbox pad, so that A and B get the gamepad defaults
static void menu_test_attach_gamepad(void)
{
	SDL_VirtualJoystickDesc pad;
	SDL_INIT_INTERFACE(&pad);
	pad.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	pad.vendor_id = 0x045e;
	pad.product_id = 0x02e0;
	pad.naxes = 6;
	pad.nbuttons = 11;
	pad.nhats = 1;
	pad.name = "Menu Test Gamepad";
	if (!ignore_joystick) deinit_joysticks();
	ignore_joystick = false;
	if (!SDL_InitSubSystem(SDL_INIT_JOYSTICK) || !SDL_AttachVirtualJoystick(&pad)) input_fail("virtual gamepad attachment failed");
	init_joysticks();
	if (joysticks != 1) input_fail("the menu test needs its virtual gamepad as the only joystick");
}

static SDL_Scancode menu_test_key(void)
{
	if (front.pad && joysticks == 0) menu_test_attach_gamepad();
	if (menu_test.step >= COUNTOF(menu_test_walk)) input_fail("menu test input after its walk");
	const unsigned int step = menu_test.step;
	if (strcmp(menu_test_walk[step].screen, front.screen) || menu_test_walk[step].page != front.page)
		input_fail("menu test reached another screen");
	if (front.selection != menu_test_walk[step].selection)
	{
		if (++menu_test.moves > 8) input_fail("menu test cannot reach its selection");
		return SDL_SCANCODE_DOWN;
	}
	menu_test.moves = 0;
	++menu_test.step;
	return menu_test_walk[step].key;
}

static void menu_test_init(void)
{
	menu_test.mode = getenv("OPENTYRIAN_MENU_TEST");
	if (!menu_test.mode || !strcmp(menu_test.mode, "trace")) return;
	if (strcmp(menu_test.mode, "keys") && strcmp(menu_test.mode, "gamepad")) input_fail("OPENTYRIAN_MENU_TEST is keys, gamepad or trace");
	front_start(menu_test_key, false);
	front.pad = !strcmp(menu_test.mode, "gamepad");
}
