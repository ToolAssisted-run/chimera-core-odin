/*
 * The Card button: what the desktop's F6 does to Virtual-On's card reader
 * (Odin's MenuSession::card_in_out), on the card kept in memory (patch
 * 0006). At the slot, the card comes back to the player's hand; in the
 * hand, it goes into the slot when the shutter is open. Shared by the core
 * and run-reference.
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */
#ifndef ODIN_CARD_H
#define ODIN_CARD_H

#include "odin/machine/chips/card_reader.hpp"

/* What the press did, for the log */
inline const char *
odin_card_press(odin::CardReader &reader)
{
	using Where = odin::CardReader::Where;

	switch (reader.where()) {
	case Where::AT_SLOT:
		/* the player's card, or a new one from the stocker, kept as "card" */
		reader.take("card");
		return reader.where() == Where::IN_HAND ? "the card at the slot taken back" : "the card at the slot taken, not whole: not kept";
	case Where::IN_HAND:
		if (!reader.shutter_open())
			return "the card slot is closed";
		return reader.insert() ? "the card put into the slot" : "the card could not be read";
	case Where::INSIDE:
		return "the card is inside the reader";
	case Where::NO_CARD:
	default:
		return "no card in hand";
	}
}

#endif
