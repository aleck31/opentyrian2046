#ifndef MENU_INPUT_H
#define MENU_INPUT_H

#include <stdbool.h>

// Menus read actions: a key, a remote button and a gamepad press each become one, without synthesised SDL events.
typedef enum
{
	MENU_ACTION_NONE,
	MENU_ACTION_UP,
	MENU_ACTION_DOWN,
	MENU_ACTION_LEFT,
	MENU_ACTION_RIGHT,
	MENU_ACTION_CONFIRM,
	MENU_ACTION_BACK,
	MENU_ACTION_DELETE,  // Delete, or a gamepad's X
} MenuAction;

// Which keyboard keys stand for actions: NAV for menus, TEXT where Space types a space, NONE where keys keep their own meaning.
typedef enum { MENU_KEYS_NAV, MENU_KEYS_TEXT, MENU_KEYS_NONE } MenuKeys;

// service_SDL_events(clear_new), then queues new gamepad presses and delivers one while no key is new.
// clear_new also drops the delivered action; the queue stays.
void menu_poll(bool clear_new);
// menu_poll's gamepad half, for loops that service SDL events elsewhere (service_wait_delay).
void menu_poll_gamepads(void);
// A new key, or a delivered gamepad action.
bool menu_new(void);
// The new key's action, else the delivered gamepad action.
MenuAction menu_action(MenuKeys keys);

#endif /* MENU_INPUT_H */
