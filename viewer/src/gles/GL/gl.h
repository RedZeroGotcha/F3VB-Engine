// v22.3: "GL/gl.h" do F3VB para OpenGL ES 3 (Android e o teste no Linux por EGL). O jogo foi escrito no OpenGL de funcao fixa
// (glBegin, matrizes, glTexEnv, neblina, teste de alfa, glTexGen): aqui cada chamada que o ES 3 nao tem vira uma funcao f1_* de
// gl1_on_gles.cpp, que guarda o estado e desenha com UM shader que faz o mesmo (textura x cor, lightmap x2, alfa, neblina linear).
// As chamadas que o ES 3 tem iguais (glBindTexture, glTexParameteri, glViewport, glClear, glBlendFunc...) vao direto.
// So entra quando o alvo e GLES (CMake: F3VB_GLES / Android). O jogo, o mapa, os personagens e a interface sao os MESMOS arquivos.
#pragma once
#include <GLES3/gl3.h>
#include <cstddef>

// enums do OpenGL 1.x que o ES nao tem
#define GL_QUADS 0x0007
#define GL_MODELVIEW 0x1700
#define GL_PROJECTION 0x1701
#define GL_MATRIX_MODE 0x0BA0
#define GL_MODELVIEW_MATRIX 0x0BA6
#define GL_PROJECTION_MATRIX 0x0BA7
#define GL_PROJECTION_STACK_DEPTH 0x0BA4
#define GL_ALPHA_TEST 0x0BC0
#define GL_FOG 0x0B60
#define GL_FOG_MODE 0x0B65
#define GL_FOG_START 0x0B63
#define GL_FOG_END 0x0B64
#define GL_FOG_COLOR 0x0B66
#define GL_LIGHTING 0x0B50
#define GL_TEXTURE_ENV 0x2300
#define GL_TEXTURE_ENV_MODE 0x2200
#define GL_MODULATE 0x2100
#define GL_REPLACE 0x1E01
#define GL_COMBINE 0x8570
#define GL_COMBINE_RGB 0x8571
#define GL_COMBINE_ALPHA 0x8572
#define GL_SOURCE0_RGB 0x8580
#define GL_SOURCE1_RGB 0x8581
#define GL_SOURCE0_ALPHA 0x8588
#define GL_SOURCE1_ALPHA 0x8589
#define GL_OPERAND0_RGB 0x8590
#define GL_OPERAND1_RGB 0x8591
#define GL_OPERAND0_ALPHA 0x8598
#define GL_OPERAND1_ALPHA 0x8599
#define GL_RGB_SCALE 0x8573
#define GL_PRIMARY_COLOR 0x8577
#define GL_PREVIOUS 0x8578
#define GL_VERTEX_ARRAY 0x8074
#define GL_NORMAL_ARRAY 0x8075
#define GL_COLOR_ARRAY 0x8076
#define GL_TEXTURE_COORD_ARRAY 0x8078
#define GL_S 0x2000
#define GL_T 0x2001
#define GL_TEXTURE_GEN_S 0x0C60
#define GL_TEXTURE_GEN_T 0x0C61
#define GL_TEXTURE_GEN_MODE 0x2500
#define GL_OBJECT_LINEAR 0x2401
#define GL_OBJECT_PLANE 0x2501
#define GL_ENABLE_BIT 0x00002000
#define GL_CURRENT_BIT 0x00000001
#define GL_TEXTURE_BIT 0x00040000
#define GL_LINE 0x1B01
#define GL_FILL 0x1B02
#define GL_FRONT 0x0404
#define GL_MULTISAMPLE 0x809D
#define GL_BGR 0x80E0
#define GL_BGRA_EXT 0x80E1
#define GL_CLAMP 0x2900
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_ALPHA
#define GL_ALPHA 0x1906
#endif
#ifndef APIENTRY
#define APIENTRY
#endif
typedef double GLdouble;

void f1_glBegin(GLenum m);
void f1_glEnd();
void f1_glVertex2f(GLfloat x, GLfloat y);
void f1_glVertex3f(GLfloat x, GLfloat y, GLfloat z);
void f1_glTexCoord2f(GLfloat s, GLfloat t);
void f1_glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void f1_glColor3f(GLfloat r, GLfloat g, GLfloat b);
void f1_glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a);
void f1_glMatrixMode(GLenum m);
void f1_glLoadIdentity();
void f1_glLoadMatrixf(const GLfloat* m);
void f1_glMultMatrixf(const GLfloat* m);
void f1_glPushMatrix();
void f1_glPopMatrix();
void f1_glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f);
void f1_glTranslatef(GLfloat x, GLfloat y, GLfloat z);
void f1_glScalef(GLfloat x, GLfloat y, GLfloat z);
void f1_glEnable(GLenum cap);
void f1_glDisable(GLenum cap);
void f1_glEnableClientState(GLenum a);
void f1_glDisableClientState(GLenum a);
void f1_glVertexPointer(GLint size, GLenum type, GLsizei stride, const void* p);
void f1_glColorPointer(GLint size, GLenum type, GLsizei stride, const void* p);
void f1_glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const void* p);
void f1_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* idx);
void f1_glDrawArrays(GLenum mode, GLint first, GLsizei count);
void f1_glTexEnvi(GLenum target, GLenum pname, GLint v);
void f1_glTexEnvf(GLenum target, GLenum pname, GLfloat v);
void f1_glAlphaFunc(GLenum func, GLclampf ref);
void f1_glFogi(GLenum p, GLint v);
void f1_glFogf(GLenum p, GLfloat v);
void f1_glFogfv(GLenum p, const GLfloat* v);
void f1_glTexGeni(GLenum c, GLenum p, GLint v);
void f1_glTexGenfv(GLenum c, GLenum p, const GLfloat* v);
void f1_glPushAttrib(GLbitfield mask);
void f1_glPopAttrib();
void f1_glPolygonMode(GLenum face, GLenum mode);
void f1_glActiveTexture(GLenum u);
void f1_glClientActiveTexture(GLenum u);
void f1_glGetFloatv(GLenum p, GLfloat* v);
void f1_glGetIntegerv(GLenum p, GLint* v);
void f1_glTexImage2D(GLenum t, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type, const void* px);
void f1_glTexSubImage2D(GLenum t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, const void* px);
void f1_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void* px);
void f1_glReadBuffer(GLenum b);
void f1_glLineWidth(GLfloat w);
void* f1_get_proc(const char* name);           // wglGetProcAddress do jogo: glActiveTexture / glClientActiveTexture / glBlendEquation
// dica: estes dados de vertice nao mudam (blocos do mapa): ficam num buffer da placa em vez de subir a cada quadro
void f1_static_array(const void* p, std::size_t bytes);
void f1_forget_static(const void* p);

#define glBegin f1_glBegin
#define glEnd f1_glEnd
#define glVertex2f f1_glVertex2f
#define glVertex3f f1_glVertex3f
#define glTexCoord2f f1_glTexCoord2f
#define glColor4f f1_glColor4f
#define glColor3f f1_glColor3f
#define glColor4ub f1_glColor4ub
#define glMatrixMode f1_glMatrixMode
#define glLoadIdentity f1_glLoadIdentity
#define glLoadMatrixf f1_glLoadMatrixf
#define glMultMatrixf f1_glMultMatrixf
#define glPushMatrix f1_glPushMatrix
#define glPopMatrix f1_glPopMatrix
#define glOrtho f1_glOrtho
#define glTranslatef f1_glTranslatef
#define glScalef f1_glScalef
#define glEnable f1_glEnable
#define glDisable f1_glDisable
#define glEnableClientState f1_glEnableClientState
#define glDisableClientState f1_glDisableClientState
#define glVertexPointer f1_glVertexPointer
#define glColorPointer f1_glColorPointer
#define glTexCoordPointer f1_glTexCoordPointer
#define glDrawElements f1_glDrawElements
#define glDrawArrays f1_glDrawArrays
#define glTexEnvi f1_glTexEnvi
#define glTexEnvf f1_glTexEnvf
#define glAlphaFunc f1_glAlphaFunc
#define glFogi f1_glFogi
#define glFogf f1_glFogf
#define glFogfv f1_glFogfv
#define glTexGeni f1_glTexGeni
#define glTexGenfv f1_glTexGenfv
#define glPushAttrib f1_glPushAttrib
#define glPopAttrib f1_glPopAttrib
#define glPolygonMode f1_glPolygonMode
#define glActiveTexture f1_glActiveTexture
#define glClientActiveTexture f1_glClientActiveTexture
#define glGetFloatv f1_glGetFloatv
#define glGetIntegerv f1_glGetIntegerv
#define glTexImage2D f1_glTexImage2D
#define glTexSubImage2D f1_glTexSubImage2D
#define glReadPixels f1_glReadPixels
#define glReadBuffer f1_glReadBuffer
#define glLineWidth f1_glLineWidth
