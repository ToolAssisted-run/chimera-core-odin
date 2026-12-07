/*
 * The wire of the core: its buttons and axes in waterbox.config's order,
 * shared by odin-core.cpp and the test drivers.
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */
#ifndef ODIN_CORE_H
#define ODIN_CORE_H

/* The cabinet's: TEST of the I/O board, the main board's Test and Service
 * switches, the two coin chutes */
#define ODIN_BTN_TEST 0
#define ODIN_BTN_BOARD_TEST 1
#define ODIN_BTN_BOARD_SERVICE 2
#define ODIN_BTN_COIN1 3
#define ODIN_BTN_COIN2 4
/* Then each player's twelve: Start, Service, Up, Down, Left, Right,
 * Push 1 to Push 6 */
#define ODIN_BTN_P1 5
#define ODIN_PLAYER_BUTTONS 12
/* Then the card: Virtual-On's card in or out of the reader (odin-card.h) */
#define ODIN_BTN_CARD (ODIN_BTN_P1 + 2 * ODIN_PLAYER_BUTTONS)
#define ODIN_BUTTONS (ODIN_BTN_CARD + 1)
/* The I/O board's eight analog channels */
#define ODIN_AXES 8

#endif
