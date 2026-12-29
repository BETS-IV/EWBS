#pragma once
#include "../core/Math.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace ewbs::blood {
enum class Region { Torso, LeftArm, RightArm };
enum class Injury { Unhurt, Light, Heavy, Incap, Dead, Unknown };
inline Region Classify(ShotSide s, float edge = .15f) {
    if (!s.valid || !std::isfinite(s.side)) return Region::Torso;
    return s.side >= edge ? Region::LeftArm : s.side <= -edge ? Region::RightArm : Region::Torso;
}
inline const char* Name(Region r) {
    return r == Region::LeftArm ? "left-arm estimate" : r == Region::RightArm ? "right-arm estimate" : "torso estimate";
}
inline bool Finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
inline float Distance(Vec3 a, Vec3 b) { Vec3 d = a-b; return std::sqrt(Dot(d,d)); }
inline float FlatDistance(Vec3 a, Vec3 b) { a.y=b.y; return Distance(a,b); }
// Smooth finite-duration radius expansion: fast early spread, gently settles at its final size.
// This is evaluated on every rendered game frame by Runtime, not just the simulation tick.
inline float PoolScale(float age, float duration, float maximum, float initial=.045f) {
    const float x=std::clamp(age/std::max(.1f,duration),0.f,1.f);
    const float start=std::min(initial,maximum);
    if(x>=1.f) return maximum;
    if(x<=0.f) return start;
    const float ease=x*x*(3.f-2.f*x); // continuous slope at both endpoints
    return start+(maximum-start)*ease;
}
// Stable avalanche hash: no global RNG state or alternating normal/footprint pattern.
inline uint32_t Mix(uint32_t x) {
    x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; return x^(x>>16);
}
inline float MovementFactor(Injury i,float light,float heavy) {
    const float reduction=i==Injury::Light?light:i==Injury::Heavy?heavy:0.f;
    return 1.f-std::clamp(reduction,0.f,.50f);
}
struct Settings {
    float armEdge=.15f, poolScale=.52f, growthSeconds=7.f, trailSpacing=.26f, bleedSeconds=32.f;
    float trailSize=1.f, footprintChance=.40f, footprintSize=.18f;
    float lightSlow=.10f, heavySlow=.25f;
    int maxPools=32, maxDrops=120, poolChance=100; // percent
    bool pools=true, trails=true, customPools=true, footprints=true, mobility=true, hiddenTrails=true;
};
struct Snapshot {
    uint32_t id=0; uintptr_t identity=0;
    Injury injury=Injury::Unknown;
    bool visible=false, pose=false;
    Vec3 center{};
    std::array<Vec3,3> anchor{};
    std::array<bool,3> anchorValid{};
    bool rootValid=false; Vec3 root{}; // living-character world/feet position, independent of animation bones
    bool hiddenTrail=false; // local-server verified hidden walking trail, never a pool
    bool serverHealthValid=false; float serverHealth=0.f;
};
struct Hit {
    uint32_t id; uintptr_t identity;
    Region region; bool front; float amount; bool shield;
};
struct Command {
    enum Kind { PoolStart, PoolStop, Drop } kind;
    uint32_t effect, human;
    uintptr_t identity;
    Vec3 position, direction;
    float scale;
    bool directional;
    float targetScale=0.f, growthSeconds=0.f;
    int footprint=0; // 1–2 left artwork, 3–4 right artwork; 0 native decal
    bool walkingRoot=false; // use a short floor ray based on the living character root
};
struct Wound {
    Region region=Region::Torso;
    bool front=true;
    float severity=0.f, remaining=0.f;
};
enum class PoolDecision { Unrolled, Allowed, Denied };
struct Record {
    uintptr_t identity=0;
    bool seenAlive=false, hadHit=false, lastValid=false, down=false, poolStarted=false, trailValid=false;
    Vec3 last{}, poolOrigin{}, trailLast{};
    float downAge=0, restAge=0, trailCarry=0;
    uint32_t poolId=0;
    int poolAttempts=0;
    PoolDecision poolDecision=PoolDecision::Unrolled;
    bool rightFoot=false, refreshBleed=false, trailUsesRoot=false;
    Injury bleedInjury=Injury::Unknown;
    float injuryBleedRemaining=0.f, trailSpeed=0.f;
    bool lastServerHealthValid=false; float lastServerHealth=0.f;
    std::vector<Wound> wounds;
};
class Model {
public:
    void Reset(uint32_t poolSeed=0x8e2b519du) { records_.clear(); nextId_=1; pools_=drops_=0; poolSeed_=poolSeed; poolRolls_=0; }
    const auto& Records() const { return records_; }
    int Pools() const { return pools_; }
    int Drops() const { return drops_; }
    // One acknowledgement per failed emitted command; only successful decals spend the mission budget.
    void RejectDrop() { if(drops_>0) --drops_; }
    void RejectPool(uint32_t human,uint32_t effect) {
        auto it=records_.find(human);
        if(it!=records_.end()&&it->second.poolId==effect) {
            auto& r=it->second; r.poolStarted=false; r.downAge=0; r.restAge=0;
        }
    }
    void AddHit(const Hit& h, const Settings& settings) {
        if (h.shield || !std::isfinite(h.amount) || h.amount<=0) return;
        if (!records_.count(h.id) && records_.size()>=2048) return;
        auto& r=Get(h.id,h.identity);
        r.hadHit=true; r.refreshBleed=true;
        auto it=std::find_if(r.wounds.begin(),r.wounds.end(),[&](const Wound& w){return w.region==h.region && w.front==h.front;});
        if (it==r.wounds.end()) {
            if (r.wounds.size()<4) { r.wounds.push_back({h.region,h.front}); it=r.wounds.end()-1; }
            else it=std::min_element(r.wounds.begin(),r.wounds.end(),[](const Wound& a,const Wound& b){return a.severity<b.severity;});
        }
        it->severity=std::min(1.f,it->severity+std::clamp(h.amount/100.f,.03f,1.f));
        it->remaining=std::max(it->remaining,settings.bleedSeconds*(.4f+.6f*it->severity));
    }
    std::vector<Command> Tick(const std::vector<Snapshot>& humans,float dt,const Settings& s) {
        std::vector<Command> out;
        if (!(dt>0) || dt>1.f) return out;
        std::unordered_map<uint32_t,uintptr_t> present;
        for (const auto& h:humans) {
            present[h.id]=h.identity;
            if (!records_.count(h.id) && records_.size()>=2048) continue;
            auto old=records_.find(h.id);
            if(old!=records_.end() && old->second.identity!=h.identity && old->second.poolStarted)
                out.push_back({Command::PoolStop,old->second.poolId,h.id,old->second.identity,old->second.poolOrigin,{},0,false});
            auto& r=Get(h.id,h.identity);
            const bool down=h.injury==Injury::Dead || h.injury==Injury::Incap || (h.injury==Injury::Unknown && r.down);
            if (!down && h.injury!=Injury::Unknown) r.seenAlive=true;
            if (!down && r.down) {
                if(r.poolStarted) out.push_back({Command::PoolStop,r.poolId,h.id,h.identity,r.poolOrigin,{},0,false});
                r.poolStarted=false; r.poolId=0; r.poolAttempts=0; r.downAge=r.restAge=0;
                r.poolDecision=PoolDecision::Unrolled;
            }
            if (down && !r.down) { r.downAge=r.restAge=0; r.lastValid=false; r.poolAttempts=0; }
            if(down!=r.down) { r.trailValid=false; r.trailCarry=0; }
            r.down=down;
            // Injury state is the authority for living bleeding, not the damage event.
            // A 1-HP or missed/hidden hit must not suppress an otherwise confirmed injury.
            const bool injured=h.injury==Injury::Light||h.injury==Injury::Heavy;
            const bool trailObserved=h.visible || (h.hiddenTrail&&injured&&h.rootValid);
            if(h.serverHealthValid && std::isfinite(h.serverHealth)) {
                if(r.lastServerHealthValid && h.serverHealth<r.lastServerHealth-.001f) r.refreshBleed=true;
                r.lastServerHealth=h.serverHealth; r.lastServerHealthValid=true;
            }
            if(h.injury==Injury::Unhurt) {
                if(r.bleedInjury!=Injury::Unknown) r.wounds.clear();
                r.bleedInjury=Injury::Unknown; r.injuryBleedRemaining=0.f;
            }
            if(injured && trailObserved && (h.injury!=r.bleedInjury || r.refreshBleed)) {
                r.bleedInjury=h.injury;
                r.injuryBleedRemaining=std::max(0.f,s.bleedSeconds);
                r.refreshBleed=false;
            }
            r.injuryBleedRemaining=std::max(0.f,r.injuryBleedRemaining-dt);
            float total=0.f, strongest=0.f; Region region=Region::Torso;
            for(auto& w:r.wounds) {
                w.remaining=std::max(0.f,w.remaining-dt);
                const float active=w.severity*std::clamp(w.remaining/std::max(1.f,s.bleedSeconds),0.f,1.f);
                total+=active;
                if(active>strongest) { strongest=active;region=w.region; }
            }
            if (!trailObserved) {
                r.lastValid=false; r.restAge=0; r.trailValid=false; r.trailCarry=0; r.trailSpeed=0;
                continue;
            }
            const bool bodyValid=h.visible && h.pose && Finite(h.center);
            const float bodySpeed=bodyValid&&r.lastValid?FlatDistance(h.center,r.last)/dt:0.f;
            if(!bodyValid) { r.lastValid=false; r.restAge=0; }
            else {
                const bool haveHistory=r.seenAlive || r.hadHit;
                const float speed=r.lastValid ? bodySpeed : 999.f;
                r.last=h.center; r.lastValid=true;
                if (down && h.injury!=Injury::Unknown && haveHistory) {
                    r.downAge+=dt;
                    // Small lateral ragdoll settling motion should not reset the timer indefinitely.
                    if(speed<.15f) r.restAge+=dt; else r.restAge=std::max(0.f,r.restAge-2.f*dt);
                    if (r.poolStarted && FlatDistance(h.center,r.poolOrigin)>.65f) {
                        out.push_back({Command::PoolStop,r.poolId,h.id,h.identity,r.poolOrigin,{},0,false});
                        r.poolStarted=false; r.restAge=0; r.downAge=0; r.poolAttempts=0;
                    }
                    if (s.pools && !r.poolStarted && r.poolAttempts<2 && pools_<s.maxPools &&
                        r.downAge>=.6f && r.restAge>=.45f) {
                        // Roll once per downed episode, not per frame, floor retry or ragdoll relocation.
                        if(r.poolDecision==PoolDecision::Unrolled) {
                            const int chance=std::clamp(s.poolChance,0,100);
                            const uint32_t roll=Mix(poolSeed_ + ++poolRolls_);
                            const uint64_t threshold=(uint64_t(chance)<<32)/100u;
                            r.poolDecision=uint64_t(roll)<threshold?PoolDecision::Allowed:PoolDecision::Denied;
                        }
                        if(r.poolDecision==PoolDecision::Allowed && s.poolChance>0) {
                            float severity=0.f;
                            for (const auto& w:r.wounds) severity+=w.severity;
                            const float maxScale=s.poolScale*std::clamp(.75f+.22f*severity,.65f,1.25f)*(h.injury==Injury::Incap?.68f:1.f);
                            r.poolOrigin=h.center; r.poolStarted=true; r.poolId=nextId_++;
                            ++pools_; ++r.poolAttempts;
                            out.push_back({Command::PoolStart,r.poolId,h.id,h.identity,h.center,{},.045f,false,maxScale,s.growthSeconds});
                        }
                    }
                }
            } // bodyValid: pools require a real skeleton pose
            // Keep bleeding finite, but maintain a usable floor for any confirmed injury.
            // Stronger wounds still influence density; tiny hits cannot suppress emission.
            if(injured && r.injuryBleedRemaining>0.f) {
                const float remaining=std::clamp(r.injuryBleedRemaining/std::max(1.f,s.bleedSeconds),0.f,1.f);
                total=std::max(total,(h.injury==Injury::Heavy?.72f:.36f)*(.35f+.65f*remaining));
            }
            const bool useRoot=!down && h.rootValid && Finite(h.root);
            if(!s.trails || total<=.025f || h.injury==Injury::Unhurt || h.injury==Injury::Unknown || (!useRoot&&!bodyValid)) {
                r.trailValid=false;r.trailCarry=0;r.trailSpeed=0;continue;
            }
            const auto ix=static_cast<size_t>(region);
            // Walking root gives real travel, independent of animation LOD or arm sway.
            // Only downed bodies use the original bone-following path.
            const Vec3 p=useRoot?h.root:(h.anchorValid[ix] ? h.center+(h.anchor[ix]-h.center)*.35f : h.center);
            if(!Finite(p)) { r.trailValid=false;r.trailSpeed=0;continue; }
            if(!r.trailValid || useRoot!=r.trailUsesRoot) {
                r.trailLast=p; r.trailCarry=0; r.trailSpeed=0; r.trailValid=true; r.trailUsesRoot=useRoot; continue;
            }
            const Vec3 previous=r.trailLast;
            const float segment=FlatDistance(p,previous);
            r.trailLast=p;
            r.trailSpeed=segment/dt;
            if(segment>2.5f) { r.trailCarry=0;continue; } // teleport / pose discontinuity
            // Root motion is authoritative for walking. For ragdolls keep the body-center
            // gate to avoid painting while only an arm animates.
            const float speed=useRoot?r.trailSpeed:(r.lastValid?bodySpeed:0.f);
            if(speed<.10f || segment<.005f) continue;
            const float severity=std::clamp(total,0.05f,1.f);
            const float injuryFactor=h.injury==Injury::Light?1.7f:h.injury==Injury::Heavy?1.15f:1.f;
            const float spacing=s.trailSpacing*injuryFactor*(1.45f-.45f*severity);
            const Vec3 dir=p-previous;
            float along=std::max(0.f,spacing-r.trailCarry);
            // Sample by distance along the actual traveled segment rather than the frame endpoint.
            int emitted=0;
            while(along<=segment && drops_<s.maxDrops && emitted<3) {
                Vec3 spot=previous+dir*(along/segment);
                const bool smear=down && ((nextId_%3)!=0);
                const float variation=.85f+float((nextId_*37u)%31)/100.f;
                float size=std::clamp((smear?.27f:.42f)*s.trailSize*(.8f+.4f*severity)*variation,.12f,.75f);
                int footprint=0;
                const uint32_t random=Mix(nextId_^Mix(h.id));
                if(!down && s.footprints && float(random&0xffffu)/65536.f<std::clamp(s.footprintChance,0.f,1.f)) {
                    const bool right=r.rightFoot;
                    r.rightFoot=!r.rightFoot; // alternate feet only; normal vs footprint is random.
                    footprint=(right?3:1)+int((random>>16)&1u);
                    const float sign=right?1.f:-1.f;
                    // Put the mark beside the torso path, not on the animated arm anchor.
                    if(!useRoot) spot=spot+(h.center-p);
                    spot.x+=sign*.10f*dir.z/segment;
                    spot.z-=sign*.10f*dir.x/segment;
                    size=std::clamp(s.footprintSize*(.92f+.16f*float((random>>24)&255u)/255.f),.08f,.32f);
                }
                out.push_back({Command::Drop,nextId_++,h.id,h.identity,spot,dir,size,smear,0.f,0.f,footprint,useRoot});
                ++drops_; ++emitted; along+=spacing;
            }
            // On a long frame shed excess work instead of issuing a delayed burst.
            r.trailCarry=std::clamp(segment-(along-spacing),0.f,spacing);
        }
        for (auto it=records_.begin();it!=records_.end();) {
            const auto p=present.find(it->first);
            if (p==present.end()||p->second!=it->second.identity) {
                auto& r=it->second;
                if(r.poolStarted) out.push_back({Command::PoolStop,r.poolId,it->first,r.identity,r.poolOrigin,{},0,false});
                it=records_.erase(it);
            } else ++it;
        }
        return out;
    }
private:
    Record& Get(uint32_t id,uintptr_t identity) {
        auto& r=records_[id];
        if (r.identity!=identity) { r=Record{}; r.identity=identity; }
        return r;
    }
    std::unordered_map<uint32_t,Record> records_;
    uint32_t nextId_=1, poolSeed_=0x8e2b519du, poolRolls_=0; int pools_=0,drops_=0;
};
}
