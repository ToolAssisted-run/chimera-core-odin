/*
 * The sockets Odin's network board would link cabinets with
 * (netbd_ring.cpp), answered as a computer with no network: a core reaches
 * nothing outside its sandbox, so the board's ring never starts and its
 * threads never run. Upstream's host/input/sockets.cpp is not built.
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */

#include "odin/host/input/sockets.hpp"

namespace odin::sockets {

bool network_up() { return false; }
void close_socket(intptr_t) {}
bool nonblocking(intptr_t) { return false; }
bool would_block() { return false; }
long send_some(intptr_t, const char *, size_t) { return -1; }
long receive_some(intptr_t, char *, size_t) { return -1; }
intptr_t listen_on(uint16_t, bool) { return NONE; }
intptr_t accept_client(intptr_t) { return NONE; }
intptr_t connect_to(const std::string &, uint16_t, int) { return NONE; }
bool readable(intptr_t, int) { return false; }
unsigned readable(intptr_t, intptr_t, int) { return 0; }
bool send_all(intptr_t, const void *, size_t) { return false; }
bool receive_all(intptr_t, void *, size_t, const std::atomic<bool> &) { return false; }

} /* namespace odin::sockets */
