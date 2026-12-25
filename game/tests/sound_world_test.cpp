// sound_world_test — replays recorded sessions (net/tests/run_stage5.sh) through SoundWorld: the fight must sound
// like one (impacts, wounds, aggro, the wolf's death), casts give precast / cast / impact and the precast stops,
// walking gives footsteps at the stride.
//   sound_world_test fight.w3dl [more.w3dl ...]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>

#include "sound_world.hpp"

using namespace w3n;

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Run { std::map<std::string, int> what, eventWhat; size_t stops = 0, requests = 0, events = 0; int unknown = 0, badLoops = 0; };

// One pass over a log; 'tables' maps every display to sound data 1 (or self to 2) and every spell to visual 1.
static Run replay(const std::vector<LoggedPacket>& pk, const std::string& tablesPath, std::set<uint32_t>* displays,
                  std::set<uint32_t>* spells) {
    GameSession s;
    SoundWorld w;
    w.load(tablesPath.c_str());
    Run run;
    std::vector<SoundReq> out;
    float pos[3] = {0, 0, 0};
    bool moving = false;
    uint32_t last = 0;
    for (const LoggedPacket& p : pk) {
        if (p.dir == 1) {
            if (MoveOp::isRelayedMove(p.opcode) || p.opcode == MoveOp::Heartbeat) {
                Reader r(p.data);
                MovementInfo m;
                if (readMovementInfo(r, m)) {
                    if (getenv("SW_DEBUG")) std::printf("move %u op %x flags %x %.2f %.2f\n", p.ms, p.opcode, m.flags, m.x, m.y);
                    moving = (m.flags & MoveFlag::MaskMoving) != 0;
                    pos[0] = m.x; pos[1] = m.y; pos[2] = m.z;
                }
            }
            continue;
        }
        s.handle(p.opcode, p.data, p.ms);
        s.objects.takeCreated();
        s.update(p.ms);
        if (spells)
            for (const GameSession::WorldSound& e : s.worldSounds) if (e.spell) spells->insert(e.spell);
        // frames between packets: 30 per second
        for (uint32_t t = last; t <= p.ms; t += 33) {
            out.clear();
            w.update(s, pos, moving, true, false, t, out);
            for (const SoundReq& q : out) {
                ++run.requests;
                if (q.stop) { ++run.stops; continue; }
                if (q.event) { ++run.events; run.eventWhat[q.what]++; continue; }   // (7.07: counted apart from the world sounds)
                run.what[q.what]++;   // 6.39: our own spell with no data of its own: a built-in event
                if (!q.sound) ++run.unknown;
                if (std::string(q.what) == "precast" && (!q.tag || !q.loopMs)) ++run.badLoops;   // stage 5.43: a precast repeats for the cast's length
            }
            if (t + 33 > p.ms) break;
        }
        last = p.ms;
        if (displays)
            for (const auto& [g, o] : s.objects.all())
                if (o.field(UF::UNIT_DISPLAYID)) displays->insert(o.field(UF::UNIT_DISPLAYID));
    }
    return run;
}

// The weather loop (SMSG_WEATHER's sound id): starts centred and indefinite, swaps on a change
// (stop + start), stops when the weather clears, the Weather switch goes off, or we swim.
static void weatherChecks() {
    GameSession s;
    SoundWorld w;
    std::vector<SoundReq> out;
    float pos[3] = {0, 0, 0};
    auto frame = [&](uint32_t t, int water = 0, bool on = true) {
        out.clear();
        w.update(s, pos, false, true, false, t, out, water, on);
        std::vector<SoundReq> wx;
        for (const SoundReq& q : out) if (std::string(q.what) == "weather") wx.push_back(q);
        return wx;
    };
    CHECK(frame(0).empty(), "weather: fine, no loop");
    s.weather.type = 1; s.weather.grade = 0.5f; s.weather.sound = 8534;
    auto a = frame(33);
    CHECK(a.size() == 1 && !a[0].stop && a[0].sound == 8534 && a[0].self && a[0].tag == SoundWorld::kWeatherTag &&
          a[0].loopMs == 0xFFFFFFFFu, "weather: rain starts one centred indefinite loop");
    CHECK(frame(66).empty(), "weather: the same rain does not restart");
    s.weather.sound = 8558;   // storm, heavy
    auto b = frame(99);
    CHECK(b.size() == 2 && b[0].stop && b[0].tag == SoundWorld::kWeatherTag && !b[1].stop && b[1].sound == 8558,
          "weather: a change stops the old loop and starts the new");
    CHECK(frame(132, 2).size() == 1, "weather: swimming silences it");
    auto c = frame(165);
    CHECK(c.size() == 1 && !c[0].stop && c[0].sound == 8558, "weather: surfacing brings it back");
    CHECK(frame(198, 0, false).size() == 1, "weather: the Weather switch off silences it");
    CHECK(frame(231).size() == 1, "weather: switch back on restarts it");
    s.weather.type = 0; s.weather.grade = 0; s.weather.sound = 0;
    auto d = frame(264);
    CHECK(d.size() == 1 && d[0].stop, "weather: clearing stops the loop");
    CHECK(frame(297).empty(), "weather: and stays stopped");
}

int main(int argc, char** argv) {
    weatherChecks();
    if (argc < 2) {
        std::printf("SOUND WORLD: %d checks, %d failed -> %s\n", g_ok + g_fail, g_fail, g_fail ? "FAIL" : "PASS");
        return g_fail ? 1 : 0;
    }
    const std::string tables = "/tmp/sound_world_test_sounds.txt";
    for (int a = 1; a < argc; ++a) {
        std::vector<LoggedPacket> pk;
        readPacketLog(argv[a], pk);
        std::set<uint32_t> displays, spells;
        { FILE* f = fopen(tables.c_str(), "w"); fclose(f); }
        Run silent = replay(pk, tables, &displays, &spells);
        {   // without tables only the built-in events (our own cast / fizzle) may sound
            size_t other = 0;
            for (const auto& [k, n] : silent.what) if (k != "spellcast" && k != "spellfail") other += (size_t)n;
            CHECK(other == 0, "%s: no tables, no world sounds (%zu)", argv[a], other);
            std::string ev;
            for (const auto& [k, n] : silent.eventWhat) ev += " " + k + "=" + std::to_string(n);
            std::printf("  %s without tables, built-in events:%s\n", argv[a], ev.c_str());
        }
        FILE* f = fopen(tables.c_str(), "w");
        for (uint32_t d : displays) fprintf(f, "D\t%u\t1\n", d);
        fprintf(f, "K\t1\t300\t301\t302\t303\t304\t305\t7\nF\t7\t330\nW\t7\t310\t311\n");
        for (int sub = 0; sub <= 20; ++sub) fprintf(f, "W\t%d\t310\t311\n", sub);
        fprintf(f, "Q\t1\t320\t321\t322\t0\t0\n");
        for (uint32_t sp : spells) fprintf(f, "P\t%u\t1\n", sp);
        fclose(f);
        Run r = replay(pk, tables, nullptr, nullptr);
        std::string sum;
        for (const auto& [k, n] : r.what) sum += " " + k + "=" + std::to_string(n);
        std::printf("  %s: %zu displays, %zu spells:%s, %zu stops\n", argv[a], displays.size(), spells.size(), sum.c_str(), r.stops);
        CHECK(r.unknown == 0, "every request names a sound");
        const std::string name = argv[a];
        if (name.find("fight") != std::string::npos) {
            CHECK(r.what["impact"] >= 3, "fight: blows land (%d)", r.what["impact"]);
            CHECK(r.what["wound"] >= 1, "fight: the victim cries out (%d)", r.what["wound"]);
            CHECK(r.what["death"] >= 1, "fight: the wolf dies (%d)", r.what["death"]);
            // the log has our position every 0.5 s (8.6 yd walked): one step per position update at most
            CHECK(r.what["step"] >= 2, "fight: footsteps walking to the wolf (%d)", r.what["step"]);
        }
        if (!spells.empty()) {
            CHECK(r.what["cast"] >= 1, "casts sound (%d)", r.what["cast"]);
            CHECK(r.stops >= (size_t)r.what["cast"], "every cast ends its precast (%zu)", r.stops);
            CHECK(r.badLoops == 0, "every precast carries the cast time as its loop length (%d bad)", r.badLoops);
        }
    }
    std::printf("SOUND WORLD: %d checks, %d failed -> %s\n", g_ok + g_fail, g_fail, g_fail ? "FAIL" : "PASS");
    return g_fail ? 1 : 0;
}
