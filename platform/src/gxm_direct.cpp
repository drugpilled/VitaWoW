// gxm_direct.cpp - see gxm_direct.hpp. Every argument is one machine word (as in gxm_replay.cpp).
#include "gxm_direct.hpp"

#if W3D_DIRECT
typedef uintptr_t Word;
extern "C" {
Word sceGxmSetVertexProgram(Word, Word);
Word sceGxmSetFragmentProgram(Word, Word);
Word sceGxmSetVertexDefaultUniformBuffer(Word, Word);
Word sceGxmSetFragmentDefaultUniformBuffer(Word, Word);
Word sceGxmSetFragmentTexture(Word, Word, Word);
Word sceGxmSetVertexStream(Word, Word, Word);
Word sceGxmDraw(Word, Word, Word, Word, Word);
Word sceGxmVertexProgramGetProgram(Word vp);
Word sceGxmFragmentProgramGetProgram(Word fp);
Word sceGxmProgramGetDefaultUniformBufferSize(Word program);
Word sceGxmProgramFindParameterByName(Word program, const char* name);
Word sceGxmProgramParameterGetCategory(Word param);
Word sceGxmProgramParameterGetType(Word param);
Word sceGxmProgramParameterGetComponentCount(Word param);
Word sceGxmProgramParameterGetArraySize(Word param);
Word sceGxmProgramParameterGetContainerIndex(Word param);
Word sceGxmProgramParameterGetResourceIndex(Word param);
// vitaGL's ring for shader numbers (not in its header: a vitaGL without it draws as before)
__attribute__((weak)) void* vglReserveUniformCircularPoolBuffer(uint32_t size);
}

namespace gxmdirect {
Live live;

bool canReserve() { return vglReserveUniformCircularPoolBuffer != nullptr; }
void* reserve(uint32_t bytes) { return vglReserveUniformCircularPoolBuffer(bytes); }

void setPrograms(Word v, Word f) {
    // (a new program wants its numbers said again: setNumbers sees them unknown)
    if (live.fprog != f) { sceGxmSetFragmentProgram(live.ctx, f); live.uniF = 0; }
    if (live.vprog != v) { sceGxmSetVertexProgram(live.ctx, v); live.uniV = 0; }
}
void setNumbers(Word v, Word f) {
    if (v && live.uniV != v) sceGxmSetVertexDefaultUniformBuffer(live.ctx, v);
    if (f && live.uniF != f) sceGxmSetFragmentDefaultUniformBuffer(live.ctx, f);
}
void setTexture(int unit, Word t) { if (live.tex[unit] != t) sceGxmSetFragmentTexture(live.ctx, (Word)unit, t); }
void setStream(int i, Word at) { if (live.stream[i] != at) sceGxmSetVertexStream(live.ctx, (Word)i, at); }
void draw(Word prim, Word fmt, Word idx, Word count) { sceGxmDraw(live.ctx, prim, fmt, idx, count); }

Word vertexShader(Word vp) { return sceGxmVertexProgramGetProgram(vp); }
Word fragmentShader(Word fp) { return sceGxmFragmentProgramGetProgram(fp); }
uint32_t numbersBytes(Word sh) { return (uint32_t)sceGxmProgramGetDefaultUniformBufferSize(sh); }
// (SceGxmParameterCategory: 1 uniform, 2 sampler; SceGxmParameterType: 0 float; container 14: the default uniform buffer)
int numberAt(Word sh, const char* name, int* vec4s) {
    const Word p = sceGxmProgramFindParameterByName(sh, name);
    if (!p) return -1;
    if (sceGxmProgramParameterGetCategory(p) != 1 || sceGxmProgramParameterGetType(p) != 0 ||
        sceGxmProgramParameterGetComponentCount(p) != 4 || sceGxmProgramParameterGetContainerIndex(p) != 14) return -2;
    *vec4s = (int)sceGxmProgramParameterGetArraySize(p);
    return (int)sceGxmProgramParameterGetResourceIndex(p);
}
int textureUnit(Word sh, const char* name) {
    const Word p = sceGxmProgramFindParameterByName(sh, name);
    return p && sceGxmProgramParameterGetCategory(p) == 2 ? (int)sceGxmProgramParameterGetResourceIndex(p) : -1;
}
}  // namespace gxmdirect
#endif
