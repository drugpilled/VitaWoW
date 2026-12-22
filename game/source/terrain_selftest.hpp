#pragma once
#include "terrain_guard.hpp"
#include "fall_diag.hpp"
#include <cstring>
#include "terrain_sweep.hpp"
#include "../../common/w3d_worldobj.h"
#include "../../common/w3d_transport_deck.h"
#include "collision_reserve.hpp"
#include <limits>
#include <vector>

namespace terrain_guard {
struct TestResult { int checks, failures; };
// Same pure fixtures on the device and desktop. No live world, mover, save or recovery.
template<class Report>
TestResult runSelfTest(Report report) {
    int checks = 0, failures = 0;
    auto check = [&](const char* name, bool ok) {
        ++checks;
        if (!ok) { ++failures; report(name); }
    };
    constexpr float R = 0.35f, T = 533.33333f;
    bool available[2][2] = {{true, true}, {true, true}};
    auto ready = [&](float x, float y) { return available[x >= 0][y >= 0]; };
    auto step = [&](float x, float y, float nx, float ny) {
        return terrain_guard::corridorReady(x, y, nx, ny, R, T, ready);
    };
    check("ready interior", step(-5, -5, -4, -4));
    check("ready seam", step(-1, -5, 1, -5));
    available[1][0] = false;
    check("missing destination collision", !step(-1, -5, 1, -5));
    check("footprint enters unavailable tile", !step(-1, -5, -0.1f, -5));
    check("parallel movement stays in ready tile", step(-1, -5, -1, -4));
    check("missing source collision", !step(1, -5, -1, -5));
    check("missing intermediate corner on diagonal", !step(-1, -1, 1, 1));
    available[1][0] = true;
    check("movement resumes when collision published", step(-1, -1, 1, 1));
    available[0][1] = false;
    check("other intermediate corner unavailable", !step(-1, -1, 1, 1));
    check("reject long move outside corner proof", !step(-1, -1, T + 1, -1));
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    check("reachable stair riser", terrain_guard::reachableStepUp(10,10.8f,1.5f));
    check("overheight wall cannot be stepped", !terrain_guard::reachableStepUp(10,12,1.5f));
    check("level wall cannot be stepped", !terrain_guard::reachableStepUp(10,10,1.5f));
    check("invalid step cannot be used", !terrain_guard::reachableStepUp(10,nan,1.5f));
    float joint=0;
    check("matching room floors permit a narrow joint",walkJointHeightAt(10,10.1f,11.5f,true,true,true,true,joint)&&joint==10);
    check("building to terrain threshold permits a narrow joint",walkJointHeightAt(10,10.1f,11.5f,true,true,true,false,joint));
    check("terrain-only cracks are not repaired as room joints",!walkJointHeightAt(10,10.1f,11.5f,true,true,false,false,joint));
    check("separate floor levels cannot bridge a gap",!walkJointHeightAt(10,9,11.5f,true,true,true,true,joint));
    check("missing opposing support cannot bridge a gap",!walkJointHeightAt(10,10,11.5f,true,false,true,true,joint));
    check("quantized step joint permits ordinary step",walkJointHeightAt(10,9.61f,11.5f,true,true,true,true,joint,jointHeightLimit(0.008,1.5f)));
    check("same step across wider open gap remains blocked",!walkJointHeightAt(10,9.61f,11.5f,true,true,true,true,joint,jointHeightLimit(0.2,1.5f)));
    check("quantized joint cannot bridge a separate storey",!walkJointHeightAt(10,8,11.5f,true,true,true,true,joint,jointHeightLimit(0.008,1.5f)));

    check("reject NaN", !step(-1, -1, nan, 1));
    check("reject infinity", !step(-1, -1, inf, 1));
    using terrain_guard::arrivalFloor;
    using terrain_guard::arrivalLiquid;
    using terrain_guard::arrivalReady;
    using terrain_guard::snapArrival;
    check("wrong pack never releases arrival", !arrivalReady(false, true, true, true));
    check("missing seam never releases arrival", !arrivalReady(true, false, true, true));
    check("no support never releases arrival", !arrivalReady(true, true, false, false));
    check("verified floor releases arrival", arrivalReady(true, true, true, false));
    check("verified liquid releases arrival", arrivalReady(true, true, false, true));
    check("near floor", arrivalFloor(10, 9, true, false, false, false, 1.5));
    check("legitimate airborne arrival", arrivalFloor(100, 10, true, false, false, false, 1.5));
    check("held height rejected", !arrivalFloor(10, 10, true, true, false, true, 1.5));
    check("dummy floor rejected", !arrivalFloor(10, -300, true, false, true, false, 1.5));
    check("real dungeon floor accepted", arrivalFloor(10, 10, true, false, true, true, 1.5));
    check("overhead floor rejected", !arrivalFloor(10, 20, true, false, false, true, 1.5));
    check("invalid floor rejected", !arrivalFloor(10, nan, true, false, false, true, 1.5));
    check("missing floor rejected", !arrivalFloor(10, 10, false, false, false, true, 1.5));
    check("deep water accepted", arrivalLiquid(10, 12, true, 1.45f));
    check("shallow or above water rejected", !arrivalLiquid(10, 10.1f, true, 1.45f));
    check("unavailable water rejected", !arrivalLiquid(10, 12, false, 1.45f));
    check("invalid water rejected", !arrivalLiquid(10, inf, true, 1.45f));
    check("near spline landing snap", snapArrival(10, 9, true, 1.5));
    check("no snap for airborne landing", !snapArrival(100, 10, true, 1.5));
    check("no snap for provisional floor", !snapArrival(10, 10, false, 1.5));
    using terrain_guard::arrivalDeck;
    check("deck supports actual passenger offset", arrivalDeck(2, 3, 4, 0, 5, 0, 5, 4));
    check("deck rejects outside offset", !arrivalDeck(20, 3, 4, 0, 5, 0, 5, 4));
    check("deck rejects floor above passenger", !arrivalDeck(2, 3, -20, 0, 5, 0, 5, 4));
    check("deck rejects floor far below passenger", !arrivalDeck(2, 3, 40, 0, 5, 0, 5, 4));
    check("deck rejects invalid bounds", !arrivalDeck(2, 3, 4, 5, 0, 0, 5, 4));
    check("deck rejects invalid offset", !arrivalDeck(nan, 3, 4, 0, 5, 0, 5, 4));
    auto deckValid = [](float x,float y,float z) {
        return arrivalDeck(x,y,z,-3,3,-3,3,0);
    };
    auto retains = [](float x,float y,float z,bool air=false) {
        return retainDeck(x,y,z,-3,3,-3,3,0,air);
    };
    check("tram grounded edge retention matches arrival", !retains(4.25f,0,0) && !deckValid(4.25f,0,0));
    check("tram grounded vertical retention matches arrival", !retains(0,0,3.5f) && !deckValid(0,0,3.5f));
    check("tram interior accepted by both predicates", retains(0,0,0) && deckValid(0,0,0));
    check("tram exact boundary agrees", retains(3,0,3) && deckValid(3,0,3) && !retains(3.01f,0,0));
    check("tram jump retains carriage without granting standing support", retains(0,0,8,true) && !deckValid(0,0,8));
    check("tram jump outside deck rejected", !retains(4.25f,0,8,true));
    check("tram nonfinite retention rejected", !retains(nan,0,0) && !retains(0,0,inf,true));
    check("established ride detaches on verified station before hold",selectRideSupport(true,false,true,false,true,false)==RideSupport::Station);
    check("missing support holds rider",selectRideSupport(true,false,true,false,false,false)==RideSupport::Hold);
    check("server arrival cannot inherit station",selectRideSupport(true,false,false,false,true,false)==RideSupport::Hold);
    check("map transfer cannot detach",selectRideSupport(true,true,true,false,true,false)==RideSupport::Hold);
    check("predicted pose cannot detach",selectRideSupport(false,false,true,false,true,false)==RideSupport::Hold);
    check("airborne rider cannot detach to stationary floor",selectRideSupport(true,false,true,false,true,true)==RideSupport::Hold);
    check("confirmed carriage takes ownership",selectRideSupport(true,false,true,true,true,false)==RideSupport::Carriage);
    terrain_sweep::Span deckSpan;
    check("tram exit interval terminates on exact deck edge",terrain_sweep::rectangleSpan(2.5f,0,3.5f,0,-3,-3,3,3,deckSpan)&&deckSpan.lo==0&&deckSpan.hi==0.5);
    terrain_sweep::Coverage joined; joined.add(deckSpan); joined.add({0.5,1});
    check("station and deck form continuous exit",joined.covered());
    terrain_sweep::Coverage cracked; cracked.add(deckSpan); cracked.add({0.51,1});
    check("sub-sample gap between carriage and station remains blocked",!cracked.covered());
    struct TestDeck {float z,x0,y0,x1,y1,fill;};
    const TestDeck collision{0,-3,-2,3,2,1},visual{0.4f,-3,-2,3,2,1},roof{2.5f,-3,-2,3,2,1},ledge{0.4f,-3,-2,3,-1,1};
    TestDeck corrected{};
    check("matching visible tram floor corrects proxy height",w3d_visible_deck_correction(collision,visual,corrected)&&corrected.z==0.4f);
    check("roof is not a deck correction",!w3d_visible_deck_correction(collision,roof,corrected));
    check("narrow ledge is not a deck correction",!w3d_visible_deck_correction(collision,ledge,corrected));
    using terrain_guard::chooseStep;
    auto clearClip = [](float&, float&) { return true; };
    auto clearAccept = [](float, float) { return true; };
    auto direct = chooseStep(0,0,1,1,8,clearClip,clearAccept);
    check("transaction commits direct candidate", direct.accepted && direct.x==1 && direct.y==1);
    check("unconstrained movement does not trigger diagnostics", !constrainedStep(1,1,direct));
    int clipCalls=0;
    auto alternate = chooseStep(0,0,1,1,8,[&](float& x,float& y) {
        ++clipCalls;
        if(x==1&&y==1) { x=2; y=2; return true; }
        if(x==1&&y==0) return false; // an independent wall blocks the X path
        return true;
    },[](float x,float y){return x!=2&&y!=2;});
    check("rejected corrected diagonal does not leak coordinates", alternate.accepted&&alternate.x==0&&alternate.y==1);
    check("alternate axes independently swept", clipCalls==3);
    check("accepted axis fallback still reports blocked direction",constrainedStep(1,1,alternate));
    check("accepted partial wall slide still reports blocked direction",constrainedStep(1,1,{0.8f,1,true}));
    auto blocked = chooseStep(0,0,1,1,8,clearClip,[](float,float){return false;});
    check("all rejected paths leave player unchanged", !blocked.accepted&&blocked.x==0&&blocked.y==0);
    check("fully blocked movement reports diagnostic",constrainedStep(1,1,blocked));
    auto invalid = chooseStep(0,0,nan,1,8,clearClip,clearAccept);
    check("reject nonfinite source request", !invalid.accepted);
    invalid=chooseStep(0,0,9,1,8,clearClip,clearAccept);
    check("reject overlong local movement before clipping",!invalid.accepted);
    invalid=chooseStep(0,0,1,0,8,[&](float& x,float&){x=nan;return true;},clearAccept);
    check("reject nonfinite corrected coordinate",!invalid.accepted);
    invalid=chooseStep(0,0,1,0,8,[](float& x,float&){x=90;return true;},clearAccept);
    check("reject overlong corrected coordinate",!invalid.accepted);
    // The emergency XY policy deliberately has no support/coverage callback.
    const auto free=chooseWallStep(0,0,1,1,clearClip);
    check("wall-only motion accepts the intended path without floor proof",free.accepted&&free.x==1&&free.y==1);
    const auto clipped=chooseWallStep(0,0,1,1,[](float& x,float&){x=0;return true;});
    check("wall-only motion respects wall projection",clipped.accepted&&clipped.x==0&&clipped.y==1);
    check("wall-only motion rejects nonfinite coordinates",!chooseWallStep(0,0,nan,0,clearClip).accepted);
    check("wall-only motion rejects unbounded steps",!chooseWallStep(0,0,9,0,clearClip).accepted);
    using terrain_guard::addSupport;
    using terrain_guard::crossedSupport;
    bool found=false; float best=0;
    addSupport(10,11,found,best); addSupport(12,11,found,best); addSupport(6,11,found,best);
    check("highest support below limit",found&&best==10);
    check("downward sweep crosses real support",crossedSupport(11,8,10,true));
    check("descending above upper layer never lands on it",!crossedSupport(11,8,12,true));
    check("not landing until floor crossed",!crossedSupport(11,10.5f,10,true));
    check("missing surface never lands",!crossedSupport(11,8,10,false));
    check("rising movement never lands",!crossedSupport(8,11,10,true));
    check("nonfinite landing rejected",!crossedSupport(11,nan,10,true));
    check("quantisation contact tolerance",crossedSupport(10,9,10.02f,true));
    check("step-up does not apply to descent",!crossedSupport(10,9,10.2f,true));
    float seamZ=0;
    check("opposing matching seam support",terrain_guard::seamSupport(10,10.1f,true,true,true,seamZ)&&seamZ==10);
    check("one-sided cliff not bridged",!terrain_guard::seamSupport(10,10,true,false,true,seamZ));
    check("cross-layer seam not bridged",!terrain_guard::seamSupport(10,10,true,true,false,seamZ));
    check("height discontinuity not bridged",!terrain_guard::seamSupport(10,11,true,true,true,seamZ));
    using terrain_guard::resolveDescent;
    auto descent=resolveDescent(20,-30,-32,0.1f,18,true,false);
    check("descent clamps before observable packet position",descent.landed&&!descent.held&&descent.z==18);
    descent=resolveDescent(20,-30,-32,0.1f,10,true,false);
    check("legitimate long fall continues",!descent.landed&&!descent.held&&descent.z<20&&descent.z>10);
    descent=resolveDescent(20,-30,-32,0.1f,0,false,false);
    check("unsupported column holds height and velocity",descent.held&&descent.z==20&&descent.velocity==-30);
    for(int i=0;i<100;++i)descent=resolveDescent(descent.z,descent.velocity,descent.velocity-2,0.1f,0,false,false);
    check("held column cannot accumulate gravity",descent.z==20&&descent.velocity==-30);
    descent=resolveDescent(20,-30,-32,0.1f,0,false,true);
    check("liquid arrival allows legitimate plunge",!descent.held&&!descent.landed&&descent.z<20);
    descent=resolveDescent(20,-30,-32,0.1f,21,true,false);
    check("overhead-only column cannot grant descent",descent.held&&descent.z==20);
    using terrain_guard::sampleSupportPath;
    int probes=0;
    check("ordinary short step probes endpoint once", sampleSupportPath(0,0,0.2f,0,[&](float x,float y){
        ++probes; return x==0.2f&&y==0;
    })&&probes==1);
    probes=0;
    check("stationary candidate still verifies support",sampleSupportPath(2,3,2,3,[&](float x,float y){
        ++probes;return x==2&&y==3;
    })&&probes==1);
    auto voidStrip=[](float x,float){return x<0.35f||x>0.8f;};
    check("intermediate void rejected despite valid endpoints",!sampleSupportPath(0,0,1.4f,0,voidStrip));
    check("reverse path detects same void",!sampleSupportPath(1.4f,0,0,0,voidStrip));
    check("diagonal intermediate void rejected",!sampleSupportPath(0,0,1.4f,1.4f,voidStrip));
    probes=0;
    check("oversized and nonfinite paths never query floor",
        !sampleSupportPath(0,0,9,0,[&](float,float){++probes;return true;})&&
        !sampleSupportPath(0,0,nan,0,[&](float,float){++probes;return true;})&&probes==0);
    probes=0;
    check("maximum path has bounded probes and exact endpoint",sampleSupportPath(0,0,8,0,[&](float x,float y){
        ++probes;return y==0&&x>0&&(probes!=23||x==8);
    })&&probes==23);
    // Prove that a rejected chord cannot commit even without any rescue path.
    auto pathStep=chooseStep(0,0,1.4f,0,maxWalkStep,clearClip,[&](float x,float y){
        return sampleSupportPath(0,0,x,y,voidStrip);
    });
    check("no position commit over void with rescue absent",!pathStep.accepted&&pathStep.x==0&&pathStep.y==0);
    pathStep=chooseStep(0,0,1.4f,1.4f,maxWalkStep,clearClip,[&](float x,float y){
        return sampleSupportPath(0,0,x,y,voidStrip);
    });
    check("independent safe alternative survives failed chord",pathStep.accepted&&pathStep.x==0&&pathStep.y==1.4f);
    check("valid lower support does not forbid a ledge fall",sampleSupportPath(0,0,2,0,[](float x,float){
        const float floor=x<1?10:-100;return arrivalFloor(10,floor,true,false,false,false,1.5f);
    }));
    {
        using namespace terrain_sweep;
        Point a{0,0,10},b{1,0,0};
        Point u{0.49f,-0.1f,5},v{0.51f,-0.1f,5},w{0.5f,0.1f,5};
        Hit h;
        descending(a,b,u,v,w,true,h);
        check("thin floor intersected between both endpoints",h.found&&h.building&&std::fabs(h.t-0.5)<1e-6&&h.z==5);
        Hit reverse;descending(b,a,u,v,w,true,reverse);
        check("upward crossing not treated as landing",!reverse.found);
        Hit ceiling;ascending(b,a,u,v,w,true,ceiling);
        check("thin ceiling hit during upward XYZ sweep",ceiling.found&&std::fabs(ceiling.t-0.5)<1e-6&&ceiling.z==5);
        W3dBlockBox door{};door.cx=0.5f;door.cy=0;door.hx=0.02f;door.hy=1;door.z0=0;door.z1=3;
        float tx=1,ty=0;
        check("closed door cannot tunnel between exterior endpoints",w3d_block_boxes_move(&door,1,0,0,0,&tx,&ty,0.1f)&&tx<0.5f);
        tx=1;ty=0;
        check("door above ordinary body does not block",!w3d_block_boxes_move(&door,1,0,0,-3,&tx,&ty,0.1f));
        tx=1;ty=0;
        check("expanded airborne body slab detects raised door",w3d_block_boxes_move(&door,1,0,0,-3,&tx,&ty,0.1f,3)&&tx<0.5f);

        Hit miss;descending({0,0.2f,10},{1,0.2f,0},u,v,w,true,miss);
        check("triangle plane crossing outside shape rejected",!miss.found);
        Hit layers;
        descending(a,b,{0,-1,2},{1,-1,2},{1,1,2},true,layers);
        descending(a,b,{0,-1,8},{1,-1,8},{0,1,8},true,layers);
        check("earliest actual floor wins independent of visit order",layers.found&&layers.z==8);
        Coverage c;
        c.add({0,0.49});c.add({0.51,1});
        check("continuous union rejects sub-probe gap",!c.covered());
        check("bracketed interval repairs only checked inner gap",c.bracketedRange(0.25,0.75,[](Span a,Span b){return b.lo-a.hi<0.03;}));
        check("bracketed interval rejects unverified gap",!c.bracketedRange(0.25,0.75,[](Span,Span){return false;}));
        Coverage oneSide;oneSide.add({0,0.49});
        check("one-sided ledge cannot bracket target",!oneSide.bracketedRange(0.25,0.75,[](Span,Span){return true;}));

        c.add({0.48,0.52});
        check("continuous union joins overlapping supports",c.covered());
        Coverage exact;
        support({0,0,1},{1,0,1},{0,-1,0},{0.5f,-1,0},{0.5f,1,0},exact);
        support({0,0,1},{1,0,1},{0,-1,0},{0.5f,1,0},{0,1,0},exact);
        support({0,0,1},{1,0,1},{0.5f,-1,0},{1,-1,0},{1,1,0},exact);
        support({0,0,1},{1,0,1},{0.5f,-1,0},{1,1,0},{0.5f,1,0},exact);
        check("shared triangle edge covers whole chord",exact.covered());
        Coverage overhead;
        support({0,0,1},{1,0,1},{0,-1,2},{2,-1,2},{0,2,2},overhead);
        check("overhead triangle cannot prove support",!overhead.covered());
        Coverage saturated;
        for(int i=0;i<129;++i)saturated.add({i/300.0,(i+0.25)/300.0});
        check("coverage saturation fails closed",!saturated.complete&&!saturated.covered());
    }
    { // Adjacent packed tile origins are computed separately by the converter.
        // At large coordinates their floating-point edges can differ by an ULP:
        // a harmless quantisation gap is not a real hole.
        using namespace terrain_sweep;
        auto tile = [](unsigned x, unsigned y, bool hole) {
            std::vector<uint8_t> bytes(sizeof(W3dGroundHeader) + 256*sizeof(W3dGroundChunk));
            auto& h = *reinterpret_cast<W3dGroundHeader*>(bytes.data());
            h.tileX=x; h.tileY=y; h.origin[0]=(31.0f-y)*W3D_GROUND_TILE_SIZE;
            h.origin[1]=(31.0f-x)*W3D_GROUND_TILE_SIZE; h.zScale=1; h.chunkCount=256;
            auto* chunks=reinterpret_cast<W3dGroundChunk*>(bytes.data()+sizeof h);
            for (unsigned i=0;i<256;++i) {
                chunks[i].flags=W3D_GROUND_CHUNK_PRESENT;
                chunks[i].holes=hole?0xffff:0;
            }
            return bytes;
        };
        int gaps=0, blocked=0, falseHoles=0;
        for (bool alongX : {false,true}) for (unsigned k=1;k<64;++k) {
            const float low=(31.0f-k)*W3D_GROUND_TILE_SIZE;
            const float seam=(32.0f-k)*W3D_GROUND_TILE_SIZE;
            if (low+W3D_GROUND_TILE_SIZE>=seam) continue;
            ++gaps;
            const auto aTile=tile(alongX?32:k,alongX?k:32,false);
            const auto bTile=tile(alongX?32:k-1,alongX?k-1:32,false);
            const auto holeTile=tile(alongX?32:k-1,alongX?k-1:32,true);
            Point a=alongX?Point{seam-0.15f,-100,1}:Point{-100,seam-0.15f,1};
            Point b=alongX?Point{seam+0.15f,-100,1}:Point{-100,seam+0.15f,1};
            auto covered=[&](const std::vector<uint8_t>& right) {
                Coverage c; unsigned work=0;
                auto visit=[&](Point u,Point v,Point w,bool,bool){support(a,b,u,v,w,c);};
                return visitGround(aTile.data(),a,b,work,visit)&&visitGround(right.data(),a,b,work,visit)&&c.covered();
            };
            if (!covered(bTile)) ++blocked;
            if (covered(holeTile)) ++falseHoles;
            std::swap(a,b);
            if (!covered(bTile)) ++blocked;
            if (covered(holeTile)) ++falseHoles;
        }
        check("independently rounded tile seams remain traversable",gaps>0&&blocked==0);
        check("tile seam correction never fills actual holes",gaps>0&&falseHoles==0);
    }
    {   // Stage 0 (#170): fall trajectory ring, format and verdicts.
        using namespace fall_diag;
        Ring ring;
        for (int i = 0; i < 300; ++i) { Frame f; f.ms = i; f.z = 60.4f - i * 0.2f; ring.push(f); }
        check("fall ring wraps at capacity", ring.size() == Ring::kCapacity && ring.at(0).ms == 44 && ring.at(255).ms == 299);
        Frame f; f.ms = 7; f.x = 1655.6f; f.y = -4349.1f; f.z = 30; f.endZ = 28.3f; f.dir = 1; f.speed = 14;
        f.vz = -35.2f; f.supportFound = true; f.supportZ = 28.3f; f.supportBuilding = true;
        f.considered = 12; f.reject = kUnderside | kNoCrossing;
        char line[320]; formatFrame(f, line, sizeof line);
        check("fall frame format carries trajectory fields",
              std::strstr(line, "1655.60 -4349.10 30.00") && std::strstr(line, "support=28.30(building)") &&
              std::strstr(line, "reject=underside+no-crossing") && std::strstr(line, "speed=14.00"));
        Ring drift; Frame d; d.z = 40; d.supportFound = true; d.supportZ = -2.83f; drift.push(d);
        check("floor overhead never seen while above it: drift-under suspect",
              classify(drift, -2.83f, 28.3f) == Verdict::DriftUnderSuspect);
        Ring rej; Frame r; r.z = 40; r.supportFound = true; r.supportZ = 28.3f; rej.push(r);
        check("floor seen in support while above it: sweep/support rejected",
              classify(rej, -2.83f, 28.3f) == Verdict::SweepRejected);
        Ring byp; Frame b; b.z = 40; b.bypass = kRide; byp.push(b);
        check("ride frame: bypass verdict", classify(byp, -2.83f, 28.3f) == Verdict::BypassState);
        Ring plain; Frame q; q.z = 10; plain.push(q);
        check("no floor above: unknown verdict", classify(plain, 0, NAN) == Verdict::Unknown);
    }
    {   // Stage 1 (#170): vertical-only floor catch, no XY vetoes.
        using namespace terrain_sweep;
        // Long fall onto a building floor at the #170 height, 20 fps steps:
        // every frame's chord either lands or stays above, never tunnels.
        {
            float z = 60.4f, vz = 0; bool landed = false;
            for (int i = 0; i < 200 && !landed; ++i) {
                const float nextVz = terrain_guard::applyGravity(vz, 0.05f);
                Hit h; descending({1655.6f,-4349.1f,z},{1655.6f,-4349.1f,z+nextVz*0.05f},
                                  {1650,-4355,28.3f},{1661,-4355,28.3f},{1661,-4343,28.3f},true,h);
                descending({1655.6f,-4349.1f,z},{1655.6f,-4349.1f,z+nextVz*0.05f},
                           {1650,-4355,28.3f},{1661,-4343,28.3f},{1650,-4343,28.3f},true,h);
                if (h.found) { landed = true; z = h.z; }
                else { z += nextVz * 0.05f; vz = nextVz; }
                check("long fall never below Orgrimmar floor before landing", z >= 28.3f - 0.001f);
            }
            check("long fall lands on building floor", landed && std::fabs(z - 28.3f) < 0.01f);
        }
        // Sloped floor side entry: feet a hair below the plane at footprint
        // entry land at the edge; deeper drift-under never teleports up.
        {
            // Plane z = 10 - x over x in [0,2] (two triangles); chord enters at x=0.
            Point u{0,-1,10}, v{2,-1,8}, w{2,1,8}, u2{0,1,10};
            auto quad=[&](Point a,Point b,Hit& h){ descending(a,b,u,v,w,true,h); descending(a,b,u,w,u2,true,h); };
            Hit edge; quad({-1,0,11.9f},{1,0,7.9f},edge);
            check("sloped side entry within tolerance lands at edge",
                  edge.found && std::fabs(edge.t-0.5)<1e-6 && std::fabs(edge.z-10)<1e-4);
            Hit under; quad({-1,0,11.0f},{1,0,7.0f},under);
            check("drift-under deeper than tolerance never teleports up", !under.found && under.underside > 0);
            Hit slope; quad({1,0,20},{1.5f,0,0},slope);
            check("fall onto slope lands on plane", slope.found && slope.z > 8 && slope.z < 10);
        }
        // Incomplete offset sweep fails the merge; complete offset wins.
        {
            Hit best; best.found = true; best.t = 0.8; best.z = 5;
            Hit off; off.found = true; off.t = 0.3; off.z = 9; off.considered = 4;
            check("incomplete offset sweep fails merge", !mergeOffsetHit(best, false, off) && !best.complete);
            Hit best2; best2.found = true; best2.t = 0.8; best2.z = 5;
            check("earlier offset hit wins merge", mergeOffsetHit(best2, true, off) && best2.t == 0.3 && best2.z == 9 && best2.considered == 4);
        }
        // Terminal velocity cap.
        {
            float vz = 0;
            for (int i = 0; i < 1000; ++i) vz = terrain_guard::applyGravity(vz, 0.05f);
            check("fall speed capped at terminal velocity", vz == -terrain_guard::kTerminalVelocity);
            check("gravity unchanged below cap",
                  std::fabs(terrain_guard::applyGravity(0, 0.05f) + terrain_guard::kGravity*0.05f) < 1e-6f);
        }
        // Liquid only when deep water is reached before any floor crossing.
        check("plunge into deep water allowed", terrain_guard::liquidReachableBeforeFloor(20, 10, 12, 1.45f, false, 0));
        check("floor above deep threshold lands first", !terrain_guard::liquidReachableBeforeFloor(20, 10, 12, 1.45f, true, 15));
        check("floor below deep threshold does not block plunge", terrain_guard::liquidReachableBeforeFloor(20, 10, 12, 1.45f, true, 5));
        check("shallow reach is not a plunge", !terrain_guard::liquidReachableBeforeFloor(20, 11, 12, 1.45f, false, 0));
        // Arrival proof-or-bounded-hold.
        check("arrival releases on proof", terrain_guard::arrivalDecision(true, 0, 3) == terrain_guard::ArrivalDecision::ReleaseProof);
        check("arrival holds briefly without proof", terrain_guard::arrivalDecision(false, 1, 3) == terrain_guard::ArrivalDecision::Hold);
        check("arrival timeout cannot soft-lock", terrain_guard::arrivalDecision(false, 3, 3) == terrain_guard::ArrivalDecision::ReleaseTimeout);
        // Anti-invisible-wall regression: XY step acceptance has no floor
        // proof input at all - narrow joints and tile edges walk through.
        const auto joint = chooseWallStep(0, 0, 0.4f, 0, clearClip);
        check("narrow indoor joint XY never vetoed by floor proof", joint.accepted && joint.x == 0.4f);
        const auto sawmill = chooseWallStep(-0.2f, 0, 0.2f, 0, clearClip);
        check("tile-edge XY never vetoed by floor proof", sawmill.accepted && sawmill.x == 0.2f);
        // Stairs at 20 fps: descent onto each tread lands, never tunnels.
        {
            bool ok = true;
            for (int tread = 0; tread < 8; ++tread) {
                const float floorZ = 10.0f - tread * 0.5f;
                auto d = terrain_guard::resolveDescent(floorZ + 0.4f, -2, -3, 0.05f, floorZ, true, false);
                // 0.4 above, falling 0.15/frame: three frames to land.
                for (int i = 0; i < 4 && !d.landed; ++i)
                    d = terrain_guard::resolveDescent(d.z, d.velocity, d.velocity - 1, 0.05f, floorZ, true, false);
                ok &= d.landed && d.z == floorZ;
            }
            check("stairs descent lands on every tread at 20 fps", ok);
        }
        // Doorway threshold + low ceiling: ceiling sweep still stops rise.
        {
            Hit ceil; ascending({0,0,0},{0,0,3},{-1,-1,2.2f},{1,-1,2.2f},{1,1,2.2f},true,ceil);
            check("low ceiling stops rise at doorway", ceil.found && std::fabs(ceil.z-2.2f)<1e-4);
        }
    }
    {   // Stage 2b: floor-only (detail) faces catch falls, never outrank real floors, never block XY.
        using namespace terrain_sweep;
        auto quadHit=[&](float deckZ,float realZ,bool haveReal){
            Hit reg,fo;
            descending({0,0,30},{0,0,0},{-2,-2,deckZ},{2,-2,deckZ},{2,2,deckZ},true,fo);
            descending({0,0,30},{0,0,0},{-2,-2,deckZ},{2,2,deckZ},{-2,2,deckZ},true,fo);
            if(haveReal){
                descending({0,0,30},{0,0,0},{-2,-2,realZ},{2,-2,realZ},{2,2,realZ},true,reg);
                descending({0,0,30},{0,0,0},{-2,-2,realZ},{2,2,realZ},{-2,2,realZ},true,reg);
            }
            return resolveFloorOnly(reg,fo);
        };
        check("detail bridge deck catches fall with no regular floor under it",
              quadHit(10,0,false).found && quadHit(10,0,false).z==10);
        check("carpet over real floor: real floor wins the fall",
              quadHit(10.2f,10,true).found && quadHit(10.2f,10,true).z==10);
        check("detail deck a step above real floor still yields to it",
              quadHit(11.4f,10,true).z==10);
        check("detail deck well above real floor is a storey and catches",
              quadHit(14,10,true).z==14);
        check("detail face under real floor never wins",
              quadHit(9,10,true).z==10);
        // Endpoint query on a synthetic COLL blob: regular floor z=10, carpet z=10.2,
        // detail deck z=20 (same XY), detail ceiling face z=25.
        std::vector<uint8_t> blob;
        {
            W3dCollHeader h{}; h.tileX=h.tileY=31; h.origin[2]=0; h.zScale=0.01f; h.gridN=1;
            auto tri=[&](float z,uint16_t flags){
                W3dCollTri t{}; const int16_t qz=int16_t(z/0.01f);
                t.x[0]=0;t.y[0]=0;t.x[1]=2000;t.y[1]=0;t.x[2]=2000;t.y[2]=2000;
                t.z[0]=t.z[1]=t.z[2]=qz; t.flags=flags; return t;
            };
            W3dCollTri tris[4]={tri(10,0),tri(10.2f,W3D_COLL_FLOOR_ONLY),
                                tri(20,W3D_COLL_FLOOR_ONLY),tri(25,W3D_COLL_FLOOR_ONLY)};
            uint32_t starts[2]={0,4}, ix[4]={0,1,2,3};
            h.triCount=4; h.indexCount=4;
            blob.resize(sizeof h);
            auto append=[&](const void* p,size_t n){
                while(blob.size()%4)blob.push_back(0);
                uint32_t off=uint32_t(blob.size());
                const auto* b=static_cast<const uint8_t*>(p);
                blob.insert(blob.end(),b,b+n); return off;
            };
            h.offCells=append(starts,sizeof starts);
            h.offIndex=append(ix,sizeof ix);
            h.offTris=append(tris,sizeof tris);
            std::memcpy(blob.data(),&h,sizeof h);
        }
        const float px=1000*W3D_COLL_XY_SCALE, py=500*W3D_COLL_XY_SCALE;
        float below=0,above=0;
        check("endpoint: carpet does not outrank real floor",
              (w3d_coll_query(blob.data(),px,py,11,&below,&above)&1) && std::fabs(below-10)<0.01f);
        below=above=0;
        check("endpoint: detail deck supports when it is the surface at the feet",
              (w3d_coll_query(blob.data(),px,py,21,&below,&above)&1) && std::fabs(below-20)<0.01f);
        below=above=0;
        const int f=w3d_coll_query(blob.data(),px,py,5,&below,&above);
        check("endpoint: overhead detail never reported above (no snap-up, no ceiling)",
              (f&2) && std::fabs(above-10)<0.01f);
        float ceil=0;
        check("ceiling query ignores detail faces",
              w3d_ceiling_above(blob.data(),px,py,21,&ceil)==0);
        // Anti-invisible-wall: a floor-only face flagged (wrongly) as a wall still cannot block XY,
        // and an ordinary floor-only deck across the path does not stop a walk under/over it.
        {
            std::vector<uint8_t> wb=blob;
            auto* tris=reinterpret_cast<W3dCollTri*>(wb.data()+reinterpret_cast<W3dCollHeader*>(wb.data())->offTris);
            tris[1].flags=uint16_t(W3D_COLL_WALL|W3D_COLL_FLOOR_ONLY);
            const uint8_t* colls[1]={wb.data()};
            float tx=px+2,ty=py;
            check("floor-only face never blocks horizontal movement",
                  !w3d_collide_move(colls,1,px-2,py,10,&tx,&ty,0.35f) && tx==px+2);
        }
        // Drift-under a detail deck still never teleports up (underside rejection applies to both tiers).
        {
            Hit fo;
            descending({-3,0,19},{3,0,15},{0,-2,20},{2,-2,20},{2,2,20},true,fo);
            descending({-3,0,19},{3,0,15},{0,-2,20},{2,2,20},{0,2,20},true,fo);
            check("drift-under detail deck rejected", !resolveFloorOnly(Hit{},fo).found);
        }
    }
    alignas(128) uint8_t reserveBacking[1024]{};
    terrain_guard::CollisionReserve reserve;
    reserve.reset(reserveBacking,sizeof reserveBacking);
    auto* ra=reserve.acquire(129);auto* rb=reserve.acquire(256);auto* rc=reserve.acquire(512);
    check("reserve aligns and tracks full allocations",ra==reserveBacking&&rb==reserveBacking+256&&rc==reserveBacking+512&&reserve.used()==1024);
    check("reserve exhaustion is fail closed",reserve.acquire(1)==nullptr&&reserve.used()==1024);
    check("foreign pointers not treated as reserve",!reserve.release(&checks));
    check("release returns actual slot without relocation",reserve.release(rb)&&reserve.used()==768);
    check("fragmented gap can be reused",reserve.acquire(128)==rb&&reserve.used()==896);
    check("oversized request cannot overflow alignment",reserve.acquire(UINT32_MAX)==nullptr);
    check("double/interior free does not corrupt usage",reserve.release(rc+1)&&reserve.used()==896);
    reserve.release(rc);reserve.release(rc);
    check("duplicate release cannot decrement twice",reserve.used()==384);
    reserve.reset();
    check("map teardown clears all reserve ownership",reserve.used()==0&&reserve.capacity()==0&&!reserve.owns(ra));
    return {checks, failures};
}
} // namespace terrain_guard
