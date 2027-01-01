// v23.1: o "GL/gl.h" do JOGO (F3VB). O jogo foi escrito no OpenGL de funcao fixa (glBegin, matrizes, glTexEnv, neblina, teste de
// alfa...). Aqui cada chamada vira uma funcao fx_* da FRENTE grafica (gfx/gl1_front.cpp), que guarda o estado, grava os desenhos do
// quadro e entrega para o backend escolhido na tela de pre-configuracao: OpenGL 4.6 (Windows/Linux), OpenGL ES 3 (Linux/Android),
// Vulkan (todos) ou Direct3D 12 (Windows). O jogo, o mapa, os personagens e a interface continuam os MESMOS arquivos.
// Nenhum cabecalho de sistema de OpenGL entra no jogo (as ferramentas F3VBMapViewer/UiPreview continuam com o OpenGL do sistema).
#pragma once
#ifndef F3VB_GFX
#define F3VB_GFX 1                 // o jogo esta na frente grafica (as poucas diferencas para o OpenGL do sistema usam isto)
#endif
#define __gl_h_ 1                  // nenhum <GL/gl.h> de sistema depois deste
#define __GL_H__ 1
#define GL_VERSION_1_1 1
#include <cstddef>
#include <cstdint>

typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef void GLvoid;
typedef signed char GLbyte;
typedef short GLshort;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLubyte;
typedef unsigned short GLushort;
typedef unsigned int GLuint;
typedef float GLfloat;
typedef float GLclampf;
typedef double GLdouble;
typedef double GLclampd;
#ifndef APIENTRY
#if defined(_WIN32)
#define APIENTRY __stdcall
#else
#define APIENTRY
#endif
#endif

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_NO_ERROR 0
#define GL_ZERO 0
#define GL_ONE 1
// primitivas
#define GL_POINTS 0x0000
#define GL_LINES 0x0001
#define GL_LINE_LOOP 0x0002
#define GL_LINE_STRIP 0x0003
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_TRIANGLE_FAN 0x0006
#define GL_QUADS 0x0007
// tipos
#define GL_BYTE 0x1400
#define GL_UNSIGNED_BYTE 0x1401
#define GL_SHORT 0x1402
#define GL_UNSIGNED_SHORT 0x1403
#define GL_INT 0x1404
#define GL_UNSIGNED_INT 0x1405
#define GL_FLOAT 0x1406
// comparacoes
#define GL_NEVER 0x0200
#define GL_LESS 0x0201
#define GL_EQUAL 0x0202
#define GL_LEQUAL 0x0203
#define GL_GREATER 0x0204
#define GL_NOTEQUAL 0x0205
#define GL_GEQUAL 0x0206
#define GL_ALWAYS 0x0207
// mistura
#define GL_SRC_COLOR 0x0300
#define GL_ONE_MINUS_SRC_COLOR 0x0301
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_DST_ALPHA 0x0304
#define GL_ONE_MINUS_DST_ALPHA 0x0305
#define GL_DST_COLOR 0x0306
#define GL_ONE_MINUS_DST_COLOR 0x0307
#define GL_FUNC_ADD 0x8006
#define GL_FUNC_SUBTRACT 0x800A
#define GL_FUNC_REVERSE_SUBTRACT 0x800B
// faces
#define GL_FRONT 0x0404
#define GL_BACK 0x0405
#define GL_FRONT_AND_BACK 0x0408
#define GL_CW 0x0900
#define GL_CCW 0x0901
#define GL_POINT 0x1B00
#define GL_LINE 0x1B01
#define GL_FILL 0x1B02
// capacidades
#define GL_FOG 0x0B60
#define GL_LIGHTING 0x0B50
#define GL_CULL_FACE 0x0B44
#define GL_DEPTH_TEST 0x0B71
#define GL_ALPHA_TEST 0x0BC0
#define GL_BLEND 0x0BE2
#define GL_SCISSOR_TEST 0x0C11
#define GL_TEXTURE_2D 0x0DE1
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_MULTISAMPLE 0x809D
#define GL_TEXTURE_GEN_S 0x0C60
#define GL_TEXTURE_GEN_T 0x0C61
// arrays
#define GL_VERTEX_ARRAY 0x8074
#define GL_NORMAL_ARRAY 0x8075
#define GL_COLOR_ARRAY 0x8076
#define GL_TEXTURE_COORD_ARRAY 0x8078
// matrizes
#define GL_MATRIX_MODE 0x0BA0
#define GL_MODELVIEW 0x1700
#define GL_PROJECTION 0x1701
#define GL_TEXTURE 0x1702
#define GL_MODELVIEW_MATRIX 0x0BA6
#define GL_PROJECTION_MATRIX 0x0BA7
#define GL_PROJECTION_STACK_DEPTH 0x0BA4
#define GL_VIEWPORT 0x0BA2
#define GL_DEPTH_BITS 0x0D56
// neblina
#define GL_FOG_MODE 0x0B65
#define GL_FOG_START 0x0B63
#define GL_FOG_END 0x0B64
#define GL_FOG_COLOR 0x0B66
#define GL_LINEAR 0x2601
// texturas
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE1 0x84C1
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_NEAREST 0x2600
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_LINEAR_MIPMAP_NEAREST 0x2701
#define GL_NEAREST_MIPMAP_LINEAR 0x2702
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_REPEAT 0x2901
#define GL_CLAMP 0x2900
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#define GL_ALPHA 0x1906
#define GL_RGB 0x1907
#define GL_RGBA 0x1908
#define GL_LUMINANCE 0x1909
#define GL_BGR 0x80E0
#define GL_BGRA_EXT 0x80E1
#define GL_BGRA 0x80E1
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ALIGNMENT 0x0D05
// ambiente de textura (glTexEnv)
#define GL_TEXTURE_ENV 0x2300
#define GL_TEXTURE_ENV_MODE 0x2200
#define GL_MODULATE 0x2100
#define GL_DECAL 0x2101
#define GL_ADD 0x0104
#define GL_REPLACE 0x1E01
#define GL_COMBINE 0x8570
#define GL_COMBINE_RGB 0x8571
#define GL_COMBINE_ALPHA 0x8572
#define GL_RGB_SCALE 0x8573
#define GL_ALPHA_SCALE 0x0D1C
#define GL_SOURCE0_RGB 0x8580
#define GL_SOURCE1_RGB 0x8581
#define GL_SOURCE0_ALPHA 0x8588
#define GL_SOURCE1_ALPHA 0x8589
#define GL_OPERAND0_RGB 0x8590
#define GL_OPERAND1_RGB 0x8591
#define GL_OPERAND0_ALPHA 0x8598
#define GL_OPERAND1_ALPHA 0x8599
#define GL_PRIMARY_COLOR 0x8577
#define GL_PREVIOUS 0x8578
#define GL_CONSTANT 0x8576
// glTexGen
#define GL_S 0x2000
#define GL_T 0x2001
#define GL_TEXTURE_GEN_MODE 0x2500
#define GL_OBJECT_PLANE 0x2501
#define GL_OBJECT_LINEAR 0x2401
// limpar / atributos
#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_CURRENT_BIT 0x00000001
#define GL_ENABLE_BIT 0x00002000
#define GL_TEXTURE_BIT 0x00040000
#define GL_COLOR_BUFFER_BIT_ATTR 0x00004000
// textos
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_EXTENSIONS 0x1F03

// ---------------------------------------------------------------------------------------------- a frente (gfx/gl1_front.cpp)
void fx_glBegin(GLenum m);
void fx_glEnd();
void fx_glVertex2f(GLfloat x, GLfloat y);
void fx_glVertex3f(GLfloat x, GLfloat y, GLfloat z);
void fx_glTexCoord2f(GLfloat s, GLfloat t);
void fx_glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void fx_glColor3f(GLfloat r, GLfloat g, GLfloat b);
void fx_glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a);
void fx_glMatrixMode(GLenum m);
void fx_glLoadIdentity();
void fx_glLoadMatrixf(const GLfloat* m);
void fx_glMultMatrixf(const GLfloat* m);
void fx_glPushMatrix();
void fx_glPopMatrix();
void fx_glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f);
void fx_glTranslatef(GLfloat x, GLfloat y, GLfloat z);
void fx_glScalef(GLfloat x, GLfloat y, GLfloat z);
void fx_glEnable(GLenum cap);
void fx_glDisable(GLenum cap);
void fx_glEnableClientState(GLenum a);
void fx_glDisableClientState(GLenum a);
void fx_glVertexPointer(GLint size, GLenum type, GLsizei stride, const void* p);
void fx_glNormalPointer(GLenum type, GLsizei stride, const void* p);
void fx_glColorPointer(GLint size, GLenum type, GLsizei stride, const void* p);
void fx_glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const void* p);
void fx_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* idx);
void fx_glDrawArrays(GLenum mode, GLint first, GLsizei count);
void fx_glTexEnvi(GLenum target, GLenum pname, GLint v);
void fx_glTexEnvf(GLenum target, GLenum pname, GLfloat v);
void fx_glAlphaFunc(GLenum func, GLclampf ref);
void fx_glFogi(GLenum p, GLint v);
void fx_glFogf(GLenum p, GLfloat v);
void fx_glFogfv(GLenum p, const GLfloat* v);
void fx_glTexGeni(GLenum c, GLenum p, GLint v);
void fx_glTexGenfv(GLenum c, GLenum p, const GLfloat* v);
void fx_glPushAttrib(GLbitfield mask);
void fx_glPopAttrib();
void fx_glPolygonMode(GLenum face, GLenum mode);
void fx_glPolygonOffset(GLfloat factor, GLfloat units);
void fx_glActiveTexture(GLenum u);
void fx_glClientActiveTexture(GLenum u);
void fx_glGetFloatv(GLenum p, GLfloat* v);
void fx_glGetIntegerv(GLenum p, GLint* v);
const GLubyte* fx_glGetString(GLenum name);
GLenum fx_glGetError();
void fx_glGenTextures(GLsizei n, GLuint* t);
void fx_glDeleteTextures(GLsizei n, const GLuint* t);
void fx_glBindTexture(GLenum target, GLuint t);
void fx_glTexParameteri(GLenum target, GLenum p, GLint v);
void fx_glTexParameterf(GLenum target, GLenum p, GLfloat v);
void fx_glTexImage2D(GLenum t, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type, const void* px);
void fx_glTexSubImage2D(GLenum t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, const void* px);
void fx_glPixelStorei(GLenum p, GLint v);
void fx_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void* px);
void fx_glReadBuffer(GLenum b);
void fx_glLineWidth(GLfloat w);
void fx_glViewport(GLint x, GLint y, GLsizei w, GLsizei h);
void fx_glScissor(GLint x, GLint y, GLsizei w, GLsizei h);
void fx_glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void fx_glClear(GLbitfield m);
void fx_glBlendFunc(GLenum s, GLenum d);
void fx_glBlendEquation(GLenum m);
void fx_glDepthFunc(GLenum f);
void fx_glDepthMask(GLboolean on);
void fx_glCullFace(GLenum m);
void fx_glFrontFace(GLenum m);
// dica: estes dados de vertice nao mudam (blocos do mapa): ficam na placa em vez de subir a cada quadro
void f1_static_array(const void* p, std::size_t bytes);
void f1_forget_static(const void* p);

#define glBegin fx_glBegin
#define glEnd fx_glEnd
#define glVertex2f fx_glVertex2f
#define glVertex3f fx_glVertex3f
#define glTexCoord2f fx_glTexCoord2f
#define glColor4f fx_glColor4f
#define glColor3f fx_glColor3f
#define glColor4ub fx_glColor4ub
#define glMatrixMode fx_glMatrixMode
#define glLoadIdentity fx_glLoadIdentity
#define glLoadMatrixf fx_glLoadMatrixf
#define glMultMatrixf fx_glMultMatrixf
#define glPushMatrix fx_glPushMatrix
#define glPopMatrix fx_glPopMatrix
#define glOrtho fx_glOrtho
#define glTranslatef fx_glTranslatef
#define glScalef fx_glScalef
#define glEnable fx_glEnable
#define glDisable fx_glDisable
#define glEnableClientState fx_glEnableClientState
#define glDisableClientState fx_glDisableClientState
#define glVertexPointer fx_glVertexPointer
#define glNormalPointer fx_glNormalPointer
#define glColorPointer fx_glColorPointer
#define glTexCoordPointer fx_glTexCoordPointer
#define glDrawElements fx_glDrawElements
#define glDrawArrays fx_glDrawArrays
#define glTexEnvi fx_glTexEnvi
#define glTexEnvf fx_glTexEnvf
#define glAlphaFunc fx_glAlphaFunc
#define glFogi fx_glFogi
#define glFogf fx_glFogf
#define glFogfv fx_glFogfv
#define glTexGeni fx_glTexGeni
#define glTexGenfv fx_glTexGenfv
#define glPushAttrib fx_glPushAttrib
#define glPopAttrib fx_glPopAttrib
#define glPolygonMode fx_glPolygonMode
#define glPolygonOffset fx_glPolygonOffset
#define glActiveTexture fx_glActiveTexture
#define glClientActiveTexture fx_glClientActiveTexture
#define glGetFloatv fx_glGetFloatv
#define glGetIntegerv fx_glGetIntegerv
#define glGetString fx_glGetString
#define glGetError fx_glGetError
#define glGenTextures fx_glGenTextures
#define glDeleteTextures fx_glDeleteTextures
#define glBindTexture fx_glBindTexture
#define glTexParameteri fx_glTexParameteri
#define glTexParameterf fx_glTexParameterf
#define glTexImage2D fx_glTexImage2D
#define glTexSubImage2D fx_glTexSubImage2D
#define glPixelStorei fx_glPixelStorei
#define glReadPixels fx_glReadPixels
#define glReadBuffer fx_glReadBuffer
#define glLineWidth fx_glLineWidth
#define glViewport fx_glViewport
#define glScissor fx_glScissor
#define glClearColor fx_glClearColor
#define glClear fx_glClear
#define glBlendFunc fx_glBlendFunc
#define glBlendEquation fx_glBlendEquation
#define glDepthFunc fx_glDepthFunc
#define glDepthMask fx_glDepthMask
#define glCullFace fx_glCullFace
#define glFrontFace fx_glFrontFace
