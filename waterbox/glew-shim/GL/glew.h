/*
 * What Odin asks of GLEW, answered by glad (waterbox/glad): the core does
 * not build GLEW, whose loader asks the window system for the functions.
 * In both builds the functions are glad's pointers, filled by glad's own
 * loader (glew_shim_load) from the driver in run-reference, from the GPU
 * bridge's wrappers in the core (chimera_gl_lookup). Only the names Odin
 * uses are here.
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */
#ifndef CHIMERA_GLEW_SHIM_H
#define CHIMERA_GLEW_SHIM_H

#include <glad/gl.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GLEW_OK 0
#define GLEW_ERROR_NO_GLX_DISPLAY 4

extern GLboolean glewExperimental;
/* Nothing to load: the functions were filled before (GLEW_OK) */
GLenum glewInit(void);
const GLubyte *glewGetErrorString(GLenum error);

/* glad loads every function through a function that finds them
 * (eglGetProcAddress, chimera_gl_lookup), and the version and the
 * extensions with them. 0 when it could not. */
int glew_shim_load(GLADloadfunc find);

#define GLEW_VERSION_4_2 GLAD_GL_VERSION_4_2
#define GLEW_VERSION_4_3 GLAD_GL_VERSION_4_3
#define GLEW_VERSION_4_5 GLAD_GL_VERSION_4_5
#define GLEW_ARB_copy_image GLAD_GL_ARB_copy_image
/* Never, though the driver has it. Odin's only use of it is a buffer the
 * translucent polygons' counts are read from, mapped once for good
 * (persistent and coherent) and kept in the renderer. Through the GPU bridge
 * such a mapping is the driver's own memory, at an address that is new every
 * time the renderer is made, so after every load the renderer, which a
 * state holds, kept another address, and two loads of one state left states
 * that differed in it (Chimera's turbo states check, 2026-12-12). Without it
 * Odin reads the counts back with glGetBufferSubData, after the same wait. */
#define GLEW_ARB_buffer_storage 0
#define GLEW_ARB_texture_barrier GLAD_GL_ARB_texture_barrier
#define GLEW_NV_texture_barrier GLAD_GL_NV_texture_barrier
#define GLEW_ARB_clip_control GLAD_GL_ARB_clip_control
#define GLEW_EXT_texture_filter_anisotropic GLAD_GL_EXT_texture_filter_anisotropic
#define GLEW_ARB_texture_storage GLAD_GL_ARB_texture_storage
#define GLEW_ARB_invalidate_subdata GLAD_GL_ARB_invalidate_subdata

#ifdef __cplusplus
}
#endif

#endif
