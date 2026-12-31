// gxm_mock.h - in front of c3d_gl.cpp in a PC build with W3D_GXM_MOCK: its GL calls go to a stand-in for vitaGL (gxm_mock.cpp).
#pragma once
#include <GLES3/gl3.h>
#include <stdint.h>
extern "C" {
void mGenBuffers(GLsizei, GLuint*); void mDeleteBuffers(GLsizei, const GLuint*); void mBindBuffer(GLenum, GLuint);
void mBufferData(GLenum, GLsizeiptr, const void*, GLenum); void mBufferSubData(GLenum, GLintptr, GLsizeiptr, const void*);
void* mMapBufferRange(GLenum, GLintptr, GLsizeiptr, GLbitfield);
void mDeleteTextures(GLsizei, const GLuint*); void mBindTexture(GLenum, GLuint); void mActiveTexture(GLenum);
void mTexParameteri(GLenum, GLenum, GLint); void mTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
void mCompressedTexImage2D(GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void*);
void mGenerateMipmap(GLenum); void mUseProgram(GLuint); void mUniform4fv(GLint, GLsizei, const GLfloat*); void mUniform4f(GLint, GLfloat, GLfloat, GLfloat, GLfloat); void mUniform1i(GLint, GLint);
void mVertexAttribPointer(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*); void mEnableVertexAttribArray(GLuint); void mDisableVertexAttribArray(GLuint);
void mVertexAttrib4f(GLuint, GLfloat, GLfloat, GLfloat, GLfloat);
void mBindFramebuffer(GLenum, GLuint); void mColorMask(GLboolean, GLboolean, GLboolean, GLboolean);
void mEnable(GLenum); void mDisable(GLenum); void mBlendFuncSeparate(GLenum, GLenum, GLenum, GLenum); void mBlendEquationSeparate(GLenum, GLenum); void mBlendFunc(GLenum, GLenum);
void mClear(GLbitfield); void mFinish(); void mFlush(); void mReadPixels(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
void mFramebufferTexture2D(GLenum, GLenum, GLenum, GLuint, GLint); void mFramebufferRenderbuffer(GLenum, GLenum, GLenum, GLuint); GLenum mCheckFramebufferStatus(GLenum);
void mDrawArrays(GLenum, GLint, GLsizei); void mDrawElements(GLenum, GLsizei, GLenum, const void*);
void* vglGetGxmTexture(GLenum);
}
#define glGenBuffers mGenBuffers
#define glDeleteBuffers mDeleteBuffers
#define glBindBuffer mBindBuffer
#define glBufferData mBufferData
#define glBufferSubData mBufferSubData
#define glMapBufferRange mMapBufferRange
#define glDeleteTextures mDeleteTextures
#define glBindTexture mBindTexture
#define glActiveTexture mActiveTexture
#define glTexParameteri mTexParameteri
#define glTexImage2D mTexImage2D
#define glCompressedTexImage2D mCompressedTexImage2D
#define glGenerateMipmap mGenerateMipmap
#define glUseProgram mUseProgram
#define glUniform4fv mUniform4fv
#define glUniform4f mUniform4f
#define glUniform1i mUniform1i
#define glVertexAttribPointer mVertexAttribPointer
#define glEnableVertexAttribArray mEnableVertexAttribArray
#define glDisableVertexAttribArray mDisableVertexAttribArray
#define glVertexAttrib4f mVertexAttrib4f
#define glBindFramebuffer mBindFramebuffer
#define glColorMask mColorMask
#define glEnable mEnable
#define glDisable mDisable
#define glBlendFuncSeparate mBlendFuncSeparate
#define glBlendEquationSeparate mBlendEquationSeparate
#define glBlendFunc mBlendFunc
#define glClear mClear
#define glFinish mFinish
#define glFlush mFlush
#define glReadPixels mReadPixels
#define glFramebufferTexture2D mFramebufferTexture2D
#define glFramebufferRenderbuffer mFramebufferRenderbuffer
#define glCheckFramebufferStatus mCheckFramebufferStatus
#define glDrawArrays mDrawArrays
#define glDrawElements mDrawElements
