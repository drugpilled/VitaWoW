#pragma once
// gxm_direct.hpp - draws handed to the graphics chip without the GL library (c3d_gl.cpp, directDraw).
//
// vitaGL works a draw out again every time: the vertex program for the attribute layout, the blend state, every texture unit, every
// stream, a copy of all shader numbers. `.dbg profiler replay` measured the chip's own calls at 3 us a draw against some 15 for the
// whole path. So c3d_gl.cpp watches what vitaGL sets for a kind of draw (Live, noted by the call wraps in gxm_replay.cpp), and once
// its own answer agreed with vitaGL's it sets only what changed since the draw before, itself.
#include <stdint.h>

#if defined(__vita__) || defined(W3D_GXM_MOCK)
#define W3D_DIRECT 1
#else
#define W3D_DIRECT 0
#endif

namespace gxmdirect {
typedef uintptr_t Word;

struct Live {                       // what the chip has been told, by anyone; 0: not known in this scene
    Word ctx = 0;
    bool scene = false;
    Word vprog = 0, fprog = 0, uniV = 0, uniF = 0;
    Word stream[16] = {}, tex[16] = {};
    uint32_t streams = 0, texs = 0;   // set since the last draw (bit per index)
    // the last draw
    Word prim = 0, fmt = 0, idx = 0, count = 0;
    uint32_t drawStreams = 0, drawTexs = 0;
    void newScene() { vprog = fprog = uniV = uniF = 0; for (Word& s : stream) s = 0; for (Word& t : tex) t = 0; streams = texs = 0; }
};
extern Live live;

// the chip's calls (gxm_direct.cpp), skipped when already set
bool canReserve();                  // the GL library's memory for shader numbers can be shared
void* reserve(uint32_t bytes);
void setPrograms(Word vprog, Word fprog);
void setNumbers(Word vertex, Word fragment);
void setTexture(int unit, Word texture);
void setStream(int i, Word at);
void draw(Word prim, Word fmt, Word idx, Word count);

// a shader's numbers: where they lie (words), how large they are
Word vertexShader(Word vprog);
Word fragmentShader(Word fprog);
uint32_t numbersBytes(Word shader);
int numberAt(Word shader, const char* name, int* vec4s);   // -1: not used by it, -2: not plain floats
int textureUnit(Word shader, const char* name);            // -1: not used
}  // namespace gxmdirect
