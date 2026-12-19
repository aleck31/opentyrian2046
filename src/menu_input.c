#include "menu_input.h"

#include "joystick.h"
#include "keyboard.h"
#include "mouse.h"

static MenuAction queue[16];
static unsigned int queue_first, queue_count;
static MenuAction delivered;

static void enqueue(MenuAction action)
{
	if (queue_count < COUNTOF(queue))
		queue[(queue_first + queue_count++) % COUNTOF(queue)] = action;
}

// Per joystick with a new press or repeat: confirm and back while held, then each pressed direction.
static void queue_gamepad_presses(void)
{
	static const MenuAction directions[4] = { MENU_ACTION_UP, MENU_ACTION_RIGHT, MENU_ACTION_DOWN, MENU_ACTION_LEFT };

	poll_joysticks();
	for (int j = 0; j < joysticks; ++j)
	{
		if (!joystick[j].input_pressed)
			continue;
		if (joystick[j].confirm)
			enqueue(MENU_ACTION_CONFIRM);
		if (joystick[j].cancel)
			enqueue(MENU_ACTION_BACK);
		if (joystick[j].remove)
			enqueue(MENU_ACTION_DELETE);
		for (unsigned int d = 0; d < COUNTOF(directions); ++d)
			if (joystick[j].direction_pressed[d])
				enqueue(directions[d]);
	}
}

void menu_poll(bool clear_new)
{
	service_SDL_events(clear_new);
	if (clear_new)
		delivered = MENU_ACTION_NONE;

	menu_poll_gamepads();
}

void menu_poll_gamepads(void)
{
	queue_gamepad_presses();

	// One action per poll, as SDL delivered one pushed key event per call
	if (!newkey && delivered == MENU_ACTION_NONE && queue_count > 0)
	{
		delivered = queue[queue_first];
		queue_first = (queue_first + 1) % COUNTOF(queue);
		--queue_count;
		mouseInactive = true;  // like a key, a gamepad press hides the pointer
	}
}

bool menu_new(void)
{
	return newkey || delivered != MENU_ACTION_NONE;
}

static MenuAction key_action(SDL_Scancode key, MenuKeys keys)
{
	if (keys == MENU_KEYS_NONE)
		return MENU_ACTION_NONE;

	switch (key)
	{
	case SDL_SCANCODE_UP:
		return MENU_ACTION_UP;
	case SDL_SCANCODE_DOWN:
		return MENU_ACTION_DOWN;
	case SDL_SCANCODE_LEFT:
		return MENU_ACTION_LEFT;
	case SDL_SCANCODE_RIGHT:
		return MENU_ACTION_RIGHT;
	case SDL_SCANCODE_SPACE:
		return keys == MENU_KEYS_NAV ? MENU_ACTION_CONFIRM : MENU_ACTION_NONE;
	case SDL_SCANCODE_RETURN:
	case SDL_SCANCODE_KP_ENTER:
	case SDL_SCANCODE_SELECT:  // a remote's OK
		return MENU_ACTION_CONFIRM;
	case SDL_SCANCODE_ESCAPE:
	case SDL_SCANCODE_AC_BACK:  // a remote's Back
		return MENU_ACTION_BACK;
	case SDL_SCANCODE_DELETE:
		return keys == MENU_KEYS_NAV ? MENU_ACTION_DELETE : MENU_ACTION_NONE;
	default:
		return MENU_ACTION_NONE;
	}
}

MenuAction menu_action(MenuKeys keys)
{
	const MenuAction action = newkey ? key_action(lastkey_scan, keys) : MENU_ACTION_NONE;
	return action != MENU_ACTION_NONE ? action : delivered;
}
