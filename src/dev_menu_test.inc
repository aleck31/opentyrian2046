// OPENTYRIAN_MENU_TEST walks the menus, tracing each screen it answers as `menu-test: SCREEN PAGE SELECTION`. `keys`
// answers with the keyboard, `gamepad` with a virtual gamepad's D-pad, A and B, and `trace` answers nothing, for input
// from outside such as adb key events. OPENTYRIAN_MENU_WALK picks the walk: `setup` (the default) or `shop`, which needs
// real time (OPENTYRIAN_FAST=0) for the story text on the way to the shop; waits that publish nothing get keyboard Return.
typedef struct { const char *screen; int page, selection; SDL_Scancode key; } MenuTestStep;

static struct
{
	const char *mode;
	const MenuTestStep *walk;
	unsigned int steps, step, moves;
} menu_test;

// Each step moves Up or Down to its selection, then presses its key. Setup's page is its menu, the shop's its curMenu.
static const MenuTestStep menu_test_setup_walk[] = {
	{ "title", 0, 4, SDL_SCANCODE_RETURN },  // Setup
	{ "setup", 1, 0, SDL_SCANCODE_RETURN },  // Graphics...
	{ "setup", 2, 2, SDL_SCANCODE_UP },
	{ "setup", 2, 1, SDL_SCANCODE_ESCAPE },
	{ "setup", 1, 1, SDL_SCANCODE_ESCAPE },
	{ "title", 0, 4, SDL_SCANCODE_ESCAPE },  // Back on the title quits.
};

// A full game to the shop, Options -> Save Game: slot 1 saved with confirm and its delete request cancelled, slot 2's
// name entry left with back; Quit Game, then Load Game's first two pages, and slot 1 deleted there: its request left
// with back once, then confirmed.
static const MenuTestStep menu_test_shop_walk[] = {
	{ "title", 0, 0, SDL_SCANCODE_RETURN },
	{ "gameplay", 0, 0, SDL_SCANCODE_RETURN },
	{ "episode", 0, 0, SDL_SCANCODE_RETURN },
	{ "difficulty", 0, 1, SDL_SCANCODE_RETURN },
	{ "shop", 0, 5, SDL_SCANCODE_RETURN },          // Options
	{ "shop", 2, 3, SDL_SCANCODE_RETURN },          // Save Game
	{ "shop", 6, 2, SDL_SCANCODE_RETURN },          // slot 1
	{ "name", 0, 0, SDL_SCANCODE_RETURN },
	{ "save-request", 0, 1, SDL_SCANCODE_RETURN },  // Yes
	{ "shop", 6, 2, SDL_SCANCODE_DELETE },          // slot 1's delete request
	{ "delete-request", 0, 0, SDL_SCANCODE_RETURN },  // Cancel
	{ "shop", 6, 3, SDL_SCANCODE_RETURN },          // slot 2
	{ "name", 0, 0, SDL_SCANCODE_ESCAPE },
	{ "shop", 6, 3, SDL_SCANCODE_ESCAPE },
	{ "shop", 2, 3, SDL_SCANCODE_ESCAPE },
	{ "shop", 0, 7, SDL_SCANCODE_RETURN },          // Quit Game
	{ "quit-request", 0, 1, SDL_SCANCODE_RETURN },  // Yes
	{ "title", 0, 1, SDL_SCANCODE_RETURN },         // Load Game
	{ "load", 0, 0, SDL_SCANCODE_RIGHT },
	{ "load", 1, 0, SDL_SCANCODE_LEFT },
	{ "load", 0, 0, SDL_SCANCODE_DELETE },
	{ "delete-request", 0, 0, SDL_SCANCODE_ESCAPE },  // starts on Cancel
	{ "load", 0, 0, SDL_SCANCODE_DELETE },
	{ "delete-request", 0, 0, SDL_SCANCODE_RIGHT },
	{ "delete-request", 0, 1, SDL_SCANCODE_RETURN },  // OK
	{ "load", 0, 0, SDL_SCANCODE_ESCAPE },
	{ "title", 0, 1, SDL_SCANCODE_ESCAPE },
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
	if (menu_test.step >= menu_test.steps) input_fail("menu test input after its walk");
	const MenuTestStep *step = &menu_test.walk[menu_test.step];
	if (strcmp(step->screen, front.screen) || step->page != front.page)
	{
		fprintf(stderr, "menu-test: step %u expects %s %d, not %s %d\n", menu_test.step, step->screen, step->page, front.screen, front.page);
		input_fail("menu test reached another screen");
	}
	if (front.selection != step->selection)
	{
		if (++menu_test.moves > 8) input_fail("menu test cannot reach its selection");
		return front.selection < step->selection ? SDL_SCANCODE_DOWN : SDL_SCANCODE_UP;
	}
	menu_test.moves = 0;
	++menu_test.step;
	return step->key;
}

static void menu_test_init(void)
{
	menu_test.mode = getenv("OPENTYRIAN_MENU_TEST");
	if (!menu_test.mode || !strcmp(menu_test.mode, "trace")) return;
	if (strcmp(menu_test.mode, "keys") && strcmp(menu_test.mode, "gamepad")) input_fail("OPENTYRIAN_MENU_TEST is keys, gamepad or trace");
	const char *walk = getenv("OPENTYRIAN_MENU_WALK");
	const bool shop = walk && !strcmp(walk, "shop");
	if (walk && !shop && strcmp(walk, "setup")) input_fail("OPENTYRIAN_MENU_WALK is setup or shop");
	menu_test.walk = shop ? menu_test_shop_walk : menu_test_setup_walk;
	menu_test.steps = shop ? COUNTOF(menu_test_shop_walk) : COUNTOF(menu_test_setup_walk);
	front_start(menu_test_key, shop);
	front.pad = !strcmp(menu_test.mode, "gamepad");
}
