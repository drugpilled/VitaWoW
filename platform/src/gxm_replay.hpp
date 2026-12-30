#pragma once
// WoWVita: `.dbg profiler floor`, its last question - how fast can the Vita draw this very picture with no game and no GL library in
// between? One frame's calls to the graphics chip's own library (SceGxm) are written down as the GL library makes them, then made
// again in a bare loop. The link wraps the calls (CMakeLists.txt, --wrap); outside a recording a wrapper is one test of a flag.
#include <cstddef>
#include <cstdint>

namespace gxmreplay {

constexpr int kTexBytes = 16, kColorBytes = 48, kDepthBytes = 20;   // SceGxmTexture, SceGxmColorSurface, SceGxmDepthStencilSurface (c3d_gl.cpp checks)

struct Result {
    bool done = false;
    const char* problem = nullptr;   // why there is no measurement
    int draws = 0, calls = 0, callsNeeded = 0;   // one frame: draws, all calls, those that change something
    float issueMs = 0, frameMs = 0;              // all calls: the processor's time to make them; one frame of many in a row
    float neededIssueMs = 0, neededFrameMs = 0;  // ... only the calls that change something
    float aloneMs = 0;                           // one frame from its first call until the chip is idle
    int same = -1;                               // the picture came out as the game drew it (1), or not (0); -1: not looked at
};

// All between frames, with the chip idle (glFinish) so that every scene is closed:
bool start();                // begin to write down; false: no memory
void nextFrame();            // the first frame is over: it only tells what was set before the second one began
void finish(size_t pictureBytes, Result* out);   // the second frame is over: replay it (about 3 s), measure, give the memory back

}  // namespace gxmreplay
