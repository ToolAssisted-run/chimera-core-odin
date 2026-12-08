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
/* The axes: what a game's analog control is, which odin-core.cpp puts on
 * the I/O board's channel the game's entry in Odin's list names. Before
 * 2026-12-08 they were the eight channels themselves, in order. */
#define ODIN_AXIS_STICK_X 0	/* a stick's or a sight's left and right, a wheel */
#define ODIN_AXIS_STICK_Y 1	/* a stick's or a sight's up and down, a lever */
#define ODIN_AXIS_STICK2_X 2	/* a second stick or lever, left and right */
#define ODIN_AXIS_STICK2_Y 3	/* a second stick or lever, up and down */
#define ODIN_AXIS_P2_STICK_X 4	/* player 2's */
#define ODIN_AXIS_P2_STICK_Y 5
#define ODIN_AXIS_GAS 6		/* a pedal: 0 released to 65535 */
#define ODIN_AXIS_BRAKE 7
#define ODIN_AXES 8
#define ODIN_AXIS_NONE 0xFF

#endif
