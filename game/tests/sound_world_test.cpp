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

// The weather loop (SMSG_WEATHER's sound id): one centred indefinite loop, swapped as the id
// changes, silenced by swimming and by the Weather switch - and the packet's smooth/instant
// flag decides the fade: smooth crossfades, instant (entering a zone) swaps at once, the
// switch/water silence with a short fade of their own.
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
    // entering a zone: instant packet, the loop starts at once, no fade
    s.weather.type = 1; s.weather.grade = 0.5f; s.weather.sound = 8534; s.weather.instant = true; ++s.weather.updates;
    auto a = frame(33);
    CHECK(a.size() == 1 && !a[0].stop && a[0].sound == 8534 && a[0].self && a[0].tag == SoundWorld::kWeatherTag &&
          a[0].loopMs == 0xFFFFFFFFu && a[0].fadeMs == 0 && a[0].ambience,
          "weather: rain starts one centred indefinite loop, no fade on entry, on the Ambience slider");
    // The slider a world voice follows, and starting muted: weather is ambience
    // (Effects muted / Ambience up still rains, and the reverse is silent), a loop
    // starts at zero volume so unmuting re-mixes it in, a one-shot does not start.
    CHECK(snd::worldVolume(true, 0.0f, 0.5f) == 0.5f, "weather volume is Ambience, not Effects");
    CHECK(snd::worldVolume(true, 0.8f, 0.0f) == 0.0f, "weather silent with Ambience muted, Effects up");
    CHECK(snd::worldVolume(false, 0.8f, 0.0f) == 0.8f, "other world sounds stay on Effects");
    CHECK(snd::worldVoiceStarts(true, 0.0f), "a loop starts muted (unmute brings it in)");
    CHECK(!snd::worldVoiceStarts(false, 0.0f), "a one-shot at zero volume does not start");
    CHECK(snd::worldVoiceStarts(false, 0.1f), "a one-shot above zero starts");
    CHECK(frame(66).empty(), "weather: the same rain does not restart");
    // the weather turns: a smooth packet crossfades old out and new in
    s.weather.sound = 8558; s.weather.instant = false; ++s.weather.updates;   // storm, heavy
    auto b = frame(99);
    CHECK(b.size() == 2 && b[0].stop && b[0].tag == SoundWorld::kWeatherTag && b[0].fadeMs == SoundWorld::kWeatherFadeMs &&
          !b[1].stop && b[1].sound == 8558 && b[1].fadeMs == SoundWorld::kWeatherFadeMs,
          "weather: a smooth change crossfades (stop and start both ramp %u ms)", SoundWorld::kWeatherFadeMs);
    CHECK(frame(132).empty(), "weather: and does not re-fade the next frame");
    // swimming silences it (short fade, no packet), surfacing brings it back the same way
    auto sw = frame(165, 2);
    CHECK(sw.size() == 1 && sw[0].stop && sw[0].fadeMs == 800, "weather: swimming fades it out");
    auto up = frame(198);
    CHECK(up.size() == 1 && !up[0].stop && up[0].sound == 8558 && up[0].fadeMs == 800, "weather: surfacing fades it back in");
    auto off = frame(231, 0, false);
    CHECK(off.size() == 1 && off[0].stop && off[0].fadeMs == 800, "weather: the Weather switch off fades it out");
    CHECK(frame(264).size() == 1, "weather: switch back on restarts it");
    // clearing smoothly fades out; an instant clear (a new zone, fine) stops at once
    s.weather.type = 0; s.weather.grade = 0; s.weather.sound = 0; s.weather.instant = false; ++s.weather.updates;
    auto d = frame(297);
    CHECK(d.size() == 1 && d[0].stop && d[0].fadeMs == SoundWorld::kWeatherFadeMs, "weather: clearing smoothly fades the loop out");
    CHECK(frame(330).empty(), "weather: and stays stopped");
    s.weather.type = 1; s.weather.sound = 8534; s.weather.instant = true; ++s.weather.updates;
    auto e = frame(363);
    CHECK(e.size() == 1 && !e[0].stop && e[0].fadeMs == 0, "weather: an instant packet starts at once");
    s.weather.type = 0; s.weather.sound = 0; s.weather.instant = true; ++s.weather.updates;
    auto f = frame(396);
    CHECK(f.size() == 1 && f[0].stop && f[0].fadeMs == 0, "weather: an instant clear stops at once");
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
