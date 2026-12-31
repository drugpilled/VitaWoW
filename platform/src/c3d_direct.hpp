// c3d_direct.hpp - part of c3d_gl.cpp: draws that go to the graphics chip without vitaGL (why: gxm_direct.hpp).
//
// A kind of draw is a shader pair, a blend state, a vertex layout and a primitive. For a new kind vitaGL makes the draw and
// directLearn() looks at what the chip was told: which patched programs, which streams, which texture where, which shader numbers.
// What directDraw() would have told it itself has to agree kAgree times before draws of that kind go direct, and vitaGL makes
// one in kCheckEvery of them afterwards, compared again. A kind that ever differs stays with vitaGL.
// Not for direct drawing (vitaGL makes them): the first draw after a target, clear or viewport; 8-bit indices; a texture that is
// missing, new or changed.
#if W3D_DIRECT
namespace {
constexpr int kAgree = 2;
constexpr u32 kCheckEvery = 512;
u32 g_checkEvery = kCheckEvery;                     // (1: a test, every draw is made by vitaGL and compared)
using gxmdirect::Word;

uint32_t g_directDraws = 0, g_directKinds = 0, g_directRefused = 0;

// the numbers of a program's two shaders, as they lie in the chip's memory
struct Numbers {
    bool ready = false, bad = false;
    int regs = 0;                                      // vertex registers (float4) at c
    int c = -1, consts = -1, buf = -1, misc = -1, flip = -1;   // word offsets (-1: not used)
    int nConsts = 0, nFlip = 0;
    int unit[3] = {-1, -1, -1};                        // the chip's texture unit of tex0..tex2
    std::vector<float> v, f;
    // what f holds
    u32 envVer = 0, bufColor = 0; int ref = 0; float flips[6] = {}; bool filled = false;
    // where v and f were last copied for the chip (good for the rest of that frame)
    Word vAt = 0, fAt = 0; u32 vFrame = 0, fFrame = 0;
};
std::unordered_map<const Program*, Numbers> g_numbers;
const Numbers* g_vOwner = nullptr;   // whose v follows g_regs (the others are filled whole)

struct Kind {
    const Program* program = nullptr;
    u32 ops = 0;
    int layout = -1, prim = -1;
    Numbers* num = nullptr;
    int agreed = 0;
    bool refused = false;
    u32 uses = 0;
    Word vprog = 0, fprog = 0, chipPrim = 0, chipFmt = 0;
    int streams = 0;
    struct { int buffer; Word at; } stream[16] = {};   // at: an offset in that vertex buffer; buffer -1: an input without data, (0, 0, 0, 1)
};
std::vector<Kind*> g_kinds[1024];

struct DirectTry {   // filled by directDraw for directLearn; program null: not a draw to learn from
    Program* program = nullptr;
    Kind* kind = nullptr;
    int buffers = 0;
    Word vertices[4] = {}, stride[4] = {};
    TexRec* tex[3] = {};
    float flip[6];
};

Kind* kindOf(const Program* p, u32 ops, int layout, int prim) {
    static Kind* last = nullptr;
    auto is = [&](const Kind* k) { return k->program == p && k->ops == ops && k->layout == layout && k->prim == prim; };
    if (last && is(last)) return last;
    const u32 h = ((u32)((uintptr_t)p >> 4) ^ ops * 2654435769u ^ (u32)layout * 40503u ^ (u32)prim) * 2654435769u;
    std::vector<Kind*>& bucket = g_kinds[h >> 22];
    for (Kind* k : bucket) if (is(k)) return last = k;
    Kind* k = new Kind();
    k->program = p; k->ops = ops; k->layout = layout; k->prim = prim;
    k->num = &g_numbers[p];
    bucket.push_back(k);
    ++g_directKinds;
    return last = k;
}

// what an input without data reads (glVertexAttrib4f in prepareDraw), for this frame
const float kNoData[4] = {0, 0, 0, 1};
Word noData() {
    static Word at = 0;
    static u32 frame = 0;
    if (!at || frame != g_frameNo) {
        at = (Word)gxmdirect::reserve(sizeof kNoData);
        memcpy((void*)at, kNoData, sizeof kNoData);
        frame = g_frameNo;
    }
    return at;
}

void refuse(Kind& k, const char* why) {
    if (k.refused) return;
    k.refused = true;
    ++g_directRefused;
    if (g_directRefused <= 20) logf("compat: direct drawing: vitaGL keeps a kind of draw (%s; blending %08x, layout %d)\n", why, (unsigned)k.ops, k.layout);
}

bool readNumbers(Numbers& n, const Program& p, Word vprog, Word fprog) {
    const Word vs = gxmdirect::vertexShader(vprog), fs = gxmdirect::fragmentShader(fprog);
    n.v.assign(gxmdirect::numbersBytes(vs) / 4, 0.0f);
    n.f.assign(gxmdirect::numbersBytes(fs) / 4, 0.0f);
    int size = 0;
    n.c = gxmdirect::numberAt(vs, "c", &size);
    n.regs = n.c >= 0 ? std::min({size, p.numRegs, (int)C3D_FVUNIF_COUNT}) : 0;
    n.consts = gxmdirect::numberAt(fs, "u_const", &n.nConsts);
    n.nConsts = std::min(n.nConsts, 6);
    n.buf = gxmdirect::numberAt(fs, "u_buf", &size);
    n.misc = gxmdirect::numberAt(fs, "u_misc", &size);
    n.flip = gxmdirect::numberAt(fs, "u_flip", &n.nFlip);
    n.nFlip = std::min(n.nFlip, 3);
    if (n.c == -2 || n.consts == -2 || n.buf == -2 || n.misc == -2 || n.flip == -2) return false;
    auto fits = [](int at, int vec4s, size_t words) { return at < 0 || (size_t)at + (size_t)vec4s * 4 <= words; };
    if (!fits(n.c, n.regs, n.v.size()) || !fits(n.consts, n.nConsts, n.f.size()) || !fits(n.buf, 1, n.f.size()) ||
        !fits(n.misc, 1, n.f.size()) || !fits(n.flip, n.nFlip, n.f.size())) return false;
    for (int u = 0; u < 3; ++u) {
        char name[8];
        snprintf(name, sizeof name, "tex%d", u);
        n.unit[u] = gxmdirect::textureUnit(fs, name);
        if (n.unit[u] > 15) return false;
    }
    return true;
}

void fillVertex(Numbers& n) {
    int first = 0, end = n.regs;
    if (g_vOwner == &n) { first = g_regsFirstD; end = std::min(end, g_regsEndD); }
    g_vOwner = &n;
    g_regsFirstD = C3D_FVUNIF_COUNT;
    g_regsEndD = 0;
    if (first >= end) return;
    float* d = n.v.data() + n.c + first * 4;
    const C3D_FVec* s = g_regs + first;
    bool changed = false;
    for (int i = first; i < end; ++i, ++s, d += 4) {
        const float q[4] = {s->x, s->y, s->z, s->w};
        if (changed || memcmp(d, q, sizeof q)) { changed = true; memcpy(d, q, sizeof q); }
    }
    if (changed) n.vAt = 0;
}

void fillFragment(Numbers& n, const float flip[6]) {
    const bool all = !n.filled;
    n.filled = true;
    if (all || n.envVer != g_envVer) {
        n.envVer = g_envVer;
        float k[24];
        for (int i = 0; i < n.nConsts; ++i) colorToVec(S.env[i].color, k + i * 4);
        if (n.consts >= 0 && n.nConsts && (all || memcmp(&n.f[n.consts], k, (size_t)n.nConsts * 16))) {
            memcpy(&n.f[n.consts], k, (size_t)n.nConsts * 16);
            n.fAt = 0;
        }
    }
    if (all || n.bufColor != S.envBufColor) {
        n.bufColor = S.envBufColor;
        if (n.buf >= 0) { colorToVec(S.envBufColor, &n.f[n.buf]); n.fAt = 0; }
    }
    if (all || n.ref != S.alphaRef) {
        n.ref = S.alphaRef;
        if (n.misc >= 0) { n.f[n.misc] = S.alphaRef / 255.0f; n.fAt = 0; }
    }
    if (n.flip >= 0 && (all || memcmp(n.flips, flip, sizeof n.flips))) {
        memcpy(n.flips, flip, sizeof n.flips);
        for (int u = 0; u < n.nFlip; ++u) { n.f[n.flip + u * 4] = flip[u * 2]; n.f[n.flip + u * 4 + 1] = flip[u * 2 + 1]; }
        n.fAt = 0;
    }
}

// A crash in here must not come back at every start: a note stands on the card from the first direct draw until some hundred
// frames went well. Found at the next start, it means "off" (as does `.dbg drawdirect off`) until `.dbg drawdirect on`.
const char* const kDirectNote = "sdmc:/3ds/w3dproto/drawdirect.txt";
u32 g_directSince = 0;   // the frame of the first direct draw (0: none yet, 0xFFFFFFFF: it went well)
void directNote(const char* text) {
    if (!text) { remove(kDirectNote); return; }
    if (FILE* f = fopen(kDirectNote, "wb")) { fputs(text, f); fclose(f); }
}
void directStart() {
    if (FILE* f = fopen(kDirectNote, "rb")) {
        fclose(f);
        g_direct = false;
        logf("compat: direct drawing is off (switched off, or the last start ended while it was new: `.dbg drawdirect on`)\n");
    }
}
void directFrame() {   // once a frame
    if (g_directSince && g_directSince != 0xFFFFFFFF && g_frameNo - g_directSince > 300) { directNote(nullptr); g_directSince = 0xFFFFFFFF; }
}

// True: drawn. False: vitaGL is to draw it; t says what to learn from that (or nothing).
bool directDraw(GPU_Primitive_t primitive, int count, Word indices, u32 vertices, DirectTry& t) {
    static const bool canReserve = gxmdirect::canReserve();
    if (!g_direct || !canReserve || g_needGl || S.buf.bufCount < 1 || S.buf.bufCount > 4 || !S.drawOn || !gxmdirect::live.scene || isOn(g_noPixels)) return false;
    Program* p = currentProgram();
    if (!p) return false;
    // the textures: known, uploaded, with the filter and wrapping of now
    for (int u = 0; u < 3; ++u) {
        t.flip[u * 2] = 1.0f;
        t.flip[u * 2 + 1] = -1.0f;
        if (!(p->texMask & (1u << u))) continue;
        TexRec* rec = S.texData[u] ? texRecAt(S.texData[u]) : nullptr;
        if (!rec || !rec->chip || rec->dirty || rec->appliedParam != S.texParam[u]) return false;
        if (rec->target) { t.flip[u * 2] = 0.0f; t.flip[u * 2 + 1] = 1.0f; }
        t.tex[u] = rec;
    }
    t.buffers = S.buf.bufCount;
    int layout = 0;
    static Layout more[4];   // (of the second buffer and on)
    for (int b = 0; b < t.buffers; ++b) {
        const C3D_BufCfg& bc = S.buf.buffers[b];
        t.stride[b] = (bc.flags[1] >> 16) & 0xFFF;
        {
            PartTimer pt(&g_gl.viewMs);
            if (!viewFor(bc.ptr, vertices * (u32)std::max<Word>(t.stride[b], 1), GL_ARRAY_BUFFER) || !g_viewChip) return false;
        }
        t.vertices[b] = g_viewChip;
        Layout& l = b ? more[b] : g_layout;
        if (!l.matches(S.attr, bc)) l.decode(S.attr, bc);
        if (l.id > 254) return false;
        layout = layout << 8 | (l.id + 1);
    }
    applyFragmentOps();   // (depth and culling go to the chip at once; blending is part of the kind)
    Kind* k = kindOf(p, G.opsKey, layout, primitive);
    if (k->refused) return false;
    t.kind = k;
    if (k->agreed < kAgree || ++k->uses % g_checkEvery == 0) { t.program = p; return false; }

    if (!g_directSince) { g_directSince = std::max(g_frameNo, 1u); directNote("trying\n"); }
    PartTimer pt(&g_gl.driverMs);
    Numbers& n = *k->num;
    gxmdirect::setPrograms(k->vprog, k->fprog);
    for (int u = 0; u < 3; ++u)
        if (t.tex[u] && n.unit[u] >= 0) { gxmdirect::setTexture(n.unit[u], t.tex[u]->chip); ++g_gl.texBindCalls; }
    if (n.regs) fillVertex(n);
    fillFragment(n, t.flip);
    if (!n.v.empty() && (!n.vAt || n.vFrame != g_frameNo)) {
        void* at = gxmdirect::reserve((u32)n.v.size() * 4);
        memcpy(at, n.v.data(), n.v.size() * 4);
        n.vAt = (Word)at; n.vFrame = g_frameNo;
        ++g_gl.uniformCalls;
    }
    if (!n.f.empty() && (!n.fAt || n.fFrame != g_frameNo)) {
        void* at = gxmdirect::reserve((u32)n.f.size() * 4);
        memcpy(at, n.f.data(), n.f.size() * 4);
        n.fAt = (Word)at; n.fFrame = g_frameNo;
        ++g_gl.uniformCalls;
    }
    gxmdirect::setNumbers(n.v.empty() ? 0 : n.vAt, n.f.empty() ? 0 : n.fAt);
    for (int i = 0; i < k->streams; ++i) gxmdirect::setStream(i, k->stream[i].buffer < 0 ? noData() : t.vertices[k->stream[i].buffer] + k->stream[i].at);
    gxmdirect::draw(k->chipPrim, k->chipFmt, indices, (Word)count);
    g_wasDirect = true;
    return true;
}

// vitaGL has just made the draw t describes: what did it tell the chip, and is that what directDraw would have?
void directLearn(const DirectTry& t, int count, Word indices) {
    Kind& k = *t.kind;
    const gxmdirect::Live& l = gxmdirect::live;
    if (l.idx != indices || l.count != (Word)count) return refuse(k, "its indices");
    const int streams = __builtin_popcount(l.drawStreams);
    if (l.drawStreams != (1u << streams) - 1) return refuse(k, "its streams");
    if (!k.vprog) {
        k.vprog = l.vprog; k.fprog = l.fprog; k.chipPrim = l.prim; k.chipFmt = l.fmt;
        k.streams = streams;
        for (int i = 0; i < streams; ++i) {
            k.stream[i] = {-1, 0};
            for (int b = t.buffers - 1; b >= 0; --b) if (l.stream[i] - t.vertices[b] < t.stride[b]) k.stream[i] = {b, l.stream[i] - t.vertices[b]};
            if (k.stream[i].buffer < 0 && memcmp((const void*)l.stream[i], kNoData, sizeof kNoData)) { k.vprog = 0; return refuse(k, "its inputs"); }
        }
        Numbers& n = *k.num;
        if (!n.ready) { n.ready = true; n.bad = !readNumbers(n, *t.program, l.vprog, l.fprog); }
        if (n.bad) return refuse(k, "its shader numbers");
    } else {
        if (k.vprog != l.vprog || k.fprog != l.fprog) return refuse(k, "its programs");
        if (k.chipPrim != l.prim || k.chipFmt != l.fmt || k.streams != streams) return refuse(k, "its shape");
        for (int i = 0; i < streams; ++i)
            if (k.stream[i].buffer < 0 ? memcmp((const void*)l.stream[i], kNoData, sizeof kNoData) != 0 : l.stream[i] != t.vertices[k.stream[i].buffer] + k.stream[i].at) return refuse(k, "its vertices");
    }
    Numbers& n = *k.num;
    u32 texs = 0;
    for (int u = 0; u < 3; ++u) {
        if (!t.tex[u] || n.unit[u] < 0) continue;
        texs |= 1u << n.unit[u];
        if (l.tex[n.unit[u]] != t.tex[u]->chip) return refuse(k, "its textures");
    }
    if (texs != l.drawTexs) return refuse(k, "its texture units");
    // (numbers vitaGL set in an earlier scene and did not set again: known to the chip, not to us. Nothing to compare)
    if ((!n.v.empty() && !l.uniV) || (!n.f.empty() && !l.uniF)) return;
    if (n.regs) fillVertex(n);
    fillFragment(n, t.flip);
    auto same = [](const std::vector<float>& mine, Word at, int from, int vec4s, int words = 0) {
        return from < 0 || !vec4s || (at && !memcmp(&mine[from], (const float*)at + from, words ? (size_t)words * 4 : (size_t)vec4s * 16));
    };
    if (!same(n.v, l.uniV, n.c, n.regs)) return refuse(k, "its vertex numbers");
    if (!same(n.f, l.uniF, n.consts, n.nConsts) || !same(n.f, l.uniF, n.buf, 1) || !same(n.f, l.uniF, n.misc, 1, 1)) return refuse(k, "its colours");
    for (int u = 0; u < n.nFlip; ++u) if (!same(n.f, l.uniF, n.flip < 0 ? -1 : n.flip + u * 4, 1, 2)) return refuse(k, "its picture sides");
    if (k.agreed < kAgree) ++k.agreed;
}
}  // namespace
#endif
