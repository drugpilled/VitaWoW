// Isolated guard -> real Mover -> decoded wire packet contract.
// No server, recovery, live character or save is involved.
#include "../source/terrain_guard.hpp"
#include "../../net/movement.hpp"
#include <cstdio>

int main() {
    using namespace terrain_guard;
    using namespace w3n;
    int checks=0,failures=0;
    auto check=[&](const char* name,bool ok){
        ++checks;if(!ok){++failures;std::printf("FAIL: %s\n",name);}
    };
    Mover mover;
    auto packetsAt=[&](float x,float y,float z){
        bool ok=!mover.queue().empty();
        for(const auto& p:mover.queue()){
            Reader reader(p.data);MovementInfo m;
            ok=readMovementInfo(reader,m)&&m.x==x&&m.y==y&&m.z==z&&ok;
        }
        return ok;
    };
    mover.reset(0,0,20,0,0);
    mover.update(MoveFlag::Forward,0,0,20,0,100);
    mover.queue().clear();
    const auto blocked=chooseStep(0,0,1.4f,0,maxWalkStep,[](float&,float&){return true;},
        [](float x,float y){return sampleSupportPath(0,0,x,y,[](float px,float){return px<0.35f||px>0.8f;});});
    mover.update(blocked.accepted?uint32_t(MoveFlag::Forward):0u,blocked.x,blocked.y,20,0,600);
    check("rejected path reports unchanged XYZ in actual stop packet",
          packetsAt(0,0,20)&&mover.queue().front().opcode==MoveOp::Stop);
    mover.queue().clear();
    mover.fall(700);
    mover.queue().clear();
    auto d=resolveDescent(20,-30,-32,0.1f,0,false,false);
    mover.update(0,0,0,d.z,0,1300);
    check("unsupported descent cannot change mover state",d.held&&mover.info().z==20);
    // An explicit falling-far heartbeat must also carry the held height.
    mover.descend(1301);
    check("unsupported descent never leaks penetration to wire",packetsAt(0,0,20));
    mover.queue().clear();
    d=resolveDescent(20,-30,-32,0.1f,18,true,false);
    mover.update(0,0,0,d.z,0,1900);
    if(d.landed) mover.land(d.z,1900);
    check("valid descent clamps all emitted packets",packetsAt(0,0,18));
    check("actual FALL_LAND packet reaches verified surface",
          d.landed&&!mover.queue().empty()&&mover.queue().back().opcode==MoveOp::FallLand);
    if(!mover.queue().empty()){
        Reader reader(mover.queue().back().data);MovementInfo m;
        check("landing clears airborne flags and retains elapsed fall time",
              readMovementInfo(reader,m)&&!(m.flags&(MoveFlag::Jumping|MoveFlag::FallingFar))&&m.fallTime==1200);
    }
    // Releasing an arrival barrier is a permission check, not a position change.
    check("unverified destination remains latched",!arrivalReady(true,false,true,false));
    check("verified destination releases latch",arrivalReady(true,true,true,false));
    mover.reset(10,20,3,0,2000);
    mover.setTransport(123,2.9f,0,0,0,2001);
    mover.queue().clear();
    mover.setPosition(10.2f,20,3.4f,0);
    check("held world-pose update emits no speculative packet",mover.queue().empty());
    mover.clearTransport(2002);
    check("disembark heartbeat publishes verified station XYZ",packetsAt(10.2f,20,3.4f));
    if (!mover.queue().empty()) {
        Reader reader(mover.queue().back().data);MovementInfo m;
        check("disembark heartbeat removes transport flag and GUID",readMovementInfo(reader,m)&&!(m.flags&MoveFlag::OnTransport)&&m.transportGuid==0);
    }
    std::printf("Terrain packet contract: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}
