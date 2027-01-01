// What a transport model's collision mesh becomes (common/w3d_transport_coll.h, data revision 31): a bare box is not used, a
// mesh with decks and walls is kept whole, a tram's walls-only cut drops its floors, an oversize one is refused.
//   g++ -std=c++20 -I common converter/tests/transport_coll_filter_test.cpp -o /tmp/tcf && /tmp/tcf
#include "w3d_transport_coll.h"
#include <cstdio>
struct P { float x, y, z; };
static int bad = 0;
#define CHECK(c, what) do { const bool ok_ = (c); std::printf("%s %s\n", ok_ ? "ok  " : "FAIL", what); bad += !ok_; } while (0)
static void quad(std::vector<P>& v, std::vector<uint16_t>& i, P a, P b, P c, P d) {
    const uint16_t k = (uint16_t)v.size();
    v.push_back(a); v.push_back(b); v.push_back(c); v.push_back(d);
    for (uint16_t n : {0, 1, 2, 0, 2, 3}) i.push_back(k + n);
}
int main() {
    std::vector<float> out;
    std::vector<P> v; std::vector<uint16_t> i;
    CHECK(w3d_transport_collision(v, i, false, out) == W3D_TCOLL_NONE, "no mesh: none");
    // a bare box: 6 quads = 12 triangles
    for (int f = 0; f < 6; ++f) quad(v, i, {0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0});
    CHECK(w3d_transport_collision(v, i, false, out) == W3D_TCOLL_COARSE && out.empty(), "a 12-triangle box is coarse: the deck rectangle stays");
    // a deck (up), a second level and four rail walls
    v.clear(); i.clear();
    quad(v, i, {-8, -3, 5.5f}, {8, -3, 5.5f}, {8, 3, 5.5f}, {-8, 3, 5.5f});
    quad(v, i, {-6, -2, 9}, {6, -2, 9}, {6, 2, 9}, {-6, 2, 9});
    quad(v, i, {-8, -3, 5.5f}, {8, -3, 5.5f}, {8, -3, 7}, {-8, -3, 7});
    quad(v, i, {8, -3, 5.5f}, {8, 3, 5.5f}, {8, 3, 7}, {8, -3, 7});
    quad(v, i, {8, 3, 5.5f}, {-8, 3, 5.5f}, {-8, 3, 7}, {8, 3, 7});
    quad(v, i, {-8, 3, 5.5f}, {-8, -3, 5.5f}, {-8, -3, 7}, {-8, 3, 7});
    quad(v, i, {-2, -1, 5.5f}, {2, -1, 5.5f}, {2, -1, 9}, {-2, -1, 9});
    CHECK(w3d_transport_collision(v, i, false, out) == W3D_TCOLL_OK && out.size() == 14 * 9, "decks and walls kept whole (14 triangles)");
    CHECK(w3d_transport_collision(v, i, true, out) == W3D_TCOLL_OK && out.size() == 10 * 9, "walls only: the 2 floors x 2 triangles are gone");
    float zmin = 1e9f, zmax = -1e9f;
    for (size_t k = 2; k < out.size(); k += 3) { zmin = std::fmin(zmin, out[k]); zmax = std::fmax(zmax, out[k]); }
    CHECK(zmin == 5.5f && zmax == 9.0f, "walls-only keeps the wall heights");
    std::vector<uint16_t> bad3 = i; bad3[0] = 60000;
    CHECK(w3d_transport_collision(v, bad3, false, out) == W3D_TCOLL_OK, "an index past the vertices skips its triangle");
    v[0].x = 900;
    CHECK(w3d_transport_collision(v, i, false, out) == W3D_TCOLL_TOOBIG && out.empty(), "past the extent the client accepts: refused");
    v[0].x = 1e30f;
    CHECK(w3d_transport_collision(v, i, false, out) == W3D_TCOLL_TOOBIG, "a coordinate past 4096: refused");
    std::printf("TRANSPORT COLLISION FILTER: %s\n", bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}
