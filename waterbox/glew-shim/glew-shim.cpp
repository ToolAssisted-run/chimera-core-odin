/*
 * The few GLEW functions Odin calls, over glad (GL/glew.h says why).
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */
#include <GL/glew.h>


extern "C" {

GLboolean glewExperimental = GL_FALSE;

GLenum glewInit(void) { return GLEW_OK; }

const GLubyte *glewGetErrorString(GLenum) { return reinterpret_cast<const GLubyte *>("no error"); }

int glew_shim_load(GLADloadfunc find) { return gladLoadGL(find); }

} /* extern "C" */
