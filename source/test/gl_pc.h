/* desktop OpenGL functions under their ES 2.0 names, for shot.c only */
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>
#define GLFUNCS(X) X(PFNGLCREATESHADERPROC, glCreateShader) X(PFNGLSHADERSOURCEPROC, glShaderSource) X(PFNGLCOMPILESHADERPROC, glCompileShader) \
 X(PFNGLGETSHADERIVPROC, glGetShaderiv) X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
 X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
 X(PFNGLUSEPROGRAMPROC, glUseProgram) X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) X(PFNGLUNIFORMMATRIX3FVPROC, glUniformMatrix3fv) \
 X(PFNGLUNIFORM4FPROC, glUniform4f) X(PFNGLUNIFORM3FPROC, glUniform3f) X(PFNGLUNIFORM1FPROC, glUniform1f) X(PFNGLUNIFORM1IPROC, glUniform1i) \
 X(PFNGLACTIVETEXTUREPROC, glActiveTexture) X(PFNGLBINDBUFFERPROC, glBindBuffer) X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
 X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) \
 X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) \
 X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage) \
 X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer)
#define DECL(t, n) extern t p_##n;
GLFUNCS(DECL)
#define glCreateShader p_glCreateShader
#define glShaderSource(a, b, c, d) p_glShaderSource(a, b, (const GLchar *const *)(c), d)
#define glCompileShader p_glCompileShader
#define glGetShaderiv p_glGetShaderiv
#define glGetShaderInfoLog p_glGetShaderInfoLog
#define glCreateProgram p_glCreateProgram
#define glAttachShader p_glAttachShader
#define glBindAttribLocation p_glBindAttribLocation
#define glLinkProgram p_glLinkProgram
#define glUseProgram p_glUseProgram
#define glGetUniformLocation p_glGetUniformLocation
#define glUniformMatrix3fv p_glUniformMatrix3fv
#define glUniform4f p_glUniform4f
#define glUniform3f p_glUniform3f
#define glUniform1f p_glUniform1f
#define glUniform1i p_glUniform1i
#define glActiveTexture p_glActiveTexture
#define glBindBuffer p_glBindBuffer
#define glVertexAttribPointer p_glVertexAttribPointer
#define glEnableVertexAttribArray p_glEnableVertexAttribArray
