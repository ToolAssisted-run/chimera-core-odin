/* The GPU bridge's guest half, for the native build, which has none: no
 * bridge is ever offered there (SetGpuBridge is not called), so these only
 * answer that nothing is installed. */
#include "gl-bridge.h"

bool chimera_gl_install(chimera_gl_bridge_fn) { return false; }
uint64_t chimera_gl_context_id(void) { return 0; }
void *chimera_gl_lookup(const char *) { return nullptr; }
