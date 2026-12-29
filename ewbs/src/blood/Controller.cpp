#include "Controller.h"
#include "Replay.h"
#include "../compat/Runtime.h"
#include <cstring>
#include <limits>
#include <chrono>
#include <atomic>
#include <mutex>
#include <unordered_map>
namespace ewbs::blood::controller {
namespace {
const DK2ML_API* api=nullptr;
Model simulation;
std::vector<Hit> pending;
std::vector<Snapshot> samples;
std::vector<void*> liveHumans;
int last=-1;
bool nativeReady=false;
int lastMode=-1;
bool modeWarning=false;
// Server list is copied only on the server update thread; client consumes POD snapshots.
std::atomic<uint64_t> serverEpoch{0}; // odd=enabled, even=disabled; changed across missions
std::mutex serverMutex;
std::vector<game::ServerHuman> serverCache;
std::chrono::steady_clock::time_point serverStamp{};
std::unordered_map<uint32_t,game::ServerHuman> serverSamples;
bool allowHiddenTrails=false;
int lastTrailReport=-1;
unsigned trailRequested=0,trailPlaced=0,trailFloorRejected=0,trailSpawnRejected=0,trailWorkRejected=0;
constexpr uint32_t probePool=0xfffffff0u,probeTrail=0xfffffff1u,probeFoot=0xfffffff2u;
int probeStage=0,probeTime=0;
Vec3 probeGround{};
bool probeGrowing=false;

int Find(const game::Bone* bones,int count,const char* name) {
    for(int i=0;i<count;++i) if(!std::strncmp(bones[i].name,name,47)) return i;
    return -1;
}
Snapshot Sample(void* human,const game::Human& h) {
    Snapshot s{};
    s.id=h.id; s.identity=reinterpret_cast<uintptr_t>(human); s.injury=game::ReadInjury(h); s.visible=!h.hidden;
    if(h.hidden) return s;
    s.root=h.origin; s.rootValid=Finite(h.origin);
    game::Bone b[game::kMaxNodes]{};
    const int n=game::Bones(human,h,b);
    const int pelvis=Find(b,n,"Bip001 Pelvis"),chest=Find(b,n,"Bip001 Spine1");
    if(pelvis<0||chest<0||!Finite(b[pelvis].world)||!Finite(b[chest].world)) return s;
    if(Distance(b[pelvis].world,b[chest].world)<.04f || Distance(b[pelvis].world,b[chest].world)>1.2f) return s;
    s.pose=true;
    s.center=(b[pelvis].world+b[chest].world)*.5f;
    s.anchor[0]=b[chest].world; s.anchorValid[0]=true;
    const char* starts[]={"Bip001 L UpperArm","Bip001 R UpperArm"};
    const char* ends[]={"Bip001 L Forearm","Bip001 R Forearm"};
    for(int i=0;i<2;++i) {
        int a=Find(b,n,starts[i]),z=Find(b,n,ends[i]);
        if(a>=0&&z>=0&&Finite(b[a].world)&&Finite(b[z].world)) {
            s.anchor[i+1]=(b[a].world+b[z].world)*.5f;
            s.anchorValid[i+1]=true;
        }
    }
    return s;
}
void Gather(void* human,void*) {
    if(samples.size()>=2048) return;
    auto h=game::Read(human);
    liveHumans.push_back(human);
    auto s=Sample(human,h);
    auto it=serverSamples.find(h.id);
    if(it!=serverSamples.end() && it->second.maxHealth==h.maxHealth) {
        const auto& auth=it->second;
        s.serverHealthValid=true; s.serverHealth=auth.health;
        const bool serverWalking=auth.injury==Injury::Light||auth.injury==Injury::Heavy||auth.injury==Injury::Unhurt;
        const bool clientDown=s.injury==Injury::Dead||s.injury==Injury::Incap;
        // For visible living humans take server HP but the displayed client position.
        // Hidden humans need the server root because client transforms may be stale.
        if(h.hidden) {
            s.injury=auth.injury;
            if(serverWalking && allowHiddenTrails && Finite(auth.root)) {
                s.root=auth.root; s.rootValid=true; s.hiddenTrail=true;
            }
        } else if(serverWalking && !clientDown) {
            s.injury=auth.injury;
        }
    }
    samples.push_back(s);
}
void Probe(int now,bool pressed,bool custom) {
    if(probeGrowing) {
        float t=std::max(0.f,(now-probeTime)*.001f);
        if(t>=6.f) {
            probeGrowing=false;
            api->Log("EWBS probe: growth sequence finished; visually confirm scale and position");
        }
    }
    if(!pressed) return;
    api->Log("EWBS F6 probe pressed: stage=%d gameTime=%d",probeStage,now);
    if(probeStage==0) {
        // Explicit human action. Select the first visible DOWNED body; never a concealed enemy.
        for(const auto& h:samples) {
            if(!h.visible||!h.pose||(h.injury!=Injury::Dead&&h.injury!=Injury::Incap)) continue;
            if(!runtime::Ground(h.identity,h.center,&probeGround)) continue;
            probeStage=1; // never repeat dangerous create if failed
            if(runtime::Spawn(probePool,true,false,probeGround,{},.25f,custom)) {
                probeTime=now; probeGrowing=true; runtime::StartAnimation(probePool,now,.85f,6.f);
                api->Log("EWBS probe: pool spawned beneath human %u, observe for 6 game seconds (oversized diagnostic pool)",h.id);
            }
            return;
        }
        api->Log("EWBS probe: no visible downed body with floor hit; kill one and retry");
    } else if(probeStage==1) {
        // A second manual press tests one directional decal, with a separate ground ray near the same corpse.
        ++probeStage;
        for(const auto& h:samples) {
            if(!h.visible||!h.pose||FlatDistance(h.center,probeGround)>1.5f) continue;
            Vec3 p;
            if(runtime::Ground(h.identity,h.center+Vec3{1.0f,0,0},&p))
                runtime::Spawn(probeTrail,false,true,p,{1,0,0},.75f);
            if(runtime::Ground(h.identity,h.center+Vec3{-1.0f,0,0},&p))
                runtime::Spawn(probeFoot,false,false,p,{1,0,0},.35f,false,1);
            break;
        }
        api->Log("EWBS probe: inspect large directional decal and footprint; wait 2 seconds before cleanup");
    } else if(probeStage==2) {
        ++probeStage; probeGrowing=false;
        const bool a=runtime::RemoveProbe(probePool),b=runtime::RemoveProbe(probeTrail),c=runtime::RemoveProbe(probeFoot);
        api->Log("EWBS probe cleanup requested pool=%d trail=%d footprint=%d; verify disappearance; restart mission before automatic mode",a,b,c);
    } else api->Log("EWBS probe complete; restart mission to run again");
}
}
namespace {
uint32_t PoolSeed() {
    const auto t=static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    return Mix(static_cast<uint32_t>(t)^static_cast<uint32_t>(t>>32));
}
}
void SetServerSampling(bool enabled) {
    if(bool(serverEpoch.load(std::memory_order_acquire)&1u)==enabled) return;
    std::lock_guard<std::mutex> lock(serverMutex);
    serverCache.clear(); serverStamp={};
    serverEpoch.fetch_add(1,std::memory_order_release);
}
uint64_t ServerEpoch() { return serverEpoch.load(std::memory_order_acquire); }
void CaptureServer(uint64_t epoch) {
    if(!(epoch&1u) || epoch!=ServerEpoch()) return;
    std::vector<game::ServerHuman> snapshot;
    snapshot.reserve(128);
    game::ReadServerHumans(snapshot);
    std::lock_guard<std::mutex> lock(serverMutex);
    if(epoch!=ServerEpoch()) return;
    serverCache.swap(snapshot); serverStamp=std::chrono::steady_clock::now();
}
void Init(const DK2ML_API* a) {api=a;nativeReady=runtime::Ready(a);simulation.Reset(PoolSeed());}
void Reset() {
    SetServerSampling(false); serverSamples.clear(); allowHiddenTrails=false;
    replay::MapReset();
    simulation.Reset(PoolSeed()); pending.clear(); samples.clear(); liveHumans.clear(); runtime::Reset();
    last=-1; lastMode=-1; modeWarning=false; lastTrailReport=-1;
    trailRequested=trailPlaced=trailFloorRejected=trailSpawnRejected=trailWorkRejected=0; probeStage=0; probeGrowing=false; probeTime=0;
}
void OnHit(void* human,const void* raw,const Settings& settings) {
    const auto d=game::ReadDamage(raw);
    if(!std::isfinite(d.amount)||d.amount<=0||d.shield||pending.size()>=512) return;
    const auto h=game::Read(human);
    if(h.hidden) return;
    game::Bone b[game::kMaxNodes]{};
    int n=game::Bones(human,h,b),pelvis=Find(b,n,"Bip001 Pelvis");
    ShotSide side=ClassifyShot(d.from,d.hit,pelvis>=0?b[pelvis].world:h.origin,h.left,h.forward);
    if(std::isfinite(h.scale)&&h.scale>.25f) side.side/=h.scale;
    // The log shows near-constant vertical hit coordinate; don't infer head/leg or treat a critical as a headshot.
    auto region=Classify(side,settings.armEdge);
    pending.push_back({h.id,reinterpret_cast<uintptr_t>(human),region,side.front,d.amount,d.shield});
    api->Log("EWBS wound id=%u damage=%.1f side=%+.3f zone=%s face=%s",h.id,d.amount,side.side,Name(region),side.front?"front":"back");
}
void Frame(const Settings& settings,int mode,bool probePressed) {
    const int now=game::TimeMs();
    if(last>=0&&now<last) {Reset();api->Log("EWBS time reset");}
    replay::LiveFrame(now);
    if(lastMode!=mode) {
        if(lastMode!=-1&&!modeWarning) {
            api->Log("EWBS mode changed; restart mission for new mode (old native entities are map-owned)"); modeWarning=true;
        }
        // Only permit switching from diagnostic to probe/automatic by map restart; avoid duplicate handles.
        if(lastMode!=-1) {pending.clear();last=now;return;}
        lastMode=mode;
    }
    if(mode==0) {
        // Keep hit classification logging without touching world rendering.
        pending.clear(); last=now; return;
    }
    if(!nativeReady||api->GetGameVersion()!=116) {pending.clear();last=now;return;}
    runtime::Animate(now);
    if(last>=0&&now-last<50&&!probePressed) return;
    float dt=last<0?.1f:std::clamp((now-last)*.001f,0.f,.25f);
    last=now;
    samples.clear(); liveHumans.clear(); serverSamples.clear();
    allowHiddenTrails=mode==2 && settings.hiddenTrails && (ServerEpoch()&1u);
    if(mode==2 && (ServerEpoch()&1u)) {
        std::lock_guard<std::mutex> lock(serverMutex);
        if(std::chrono::steady_clock::now()-serverStamp<std::chrono::milliseconds(750))
            for(const auto& h:serverCache) serverSamples.emplace(h.id,h);
    }
    game::ForEachHuman(Gather,nullptr);
    runtime::BeginFrame(liveHumans);
    if(mode==1) { pending.clear(); Probe(now,probePressed,settings.customPools);return; }
    if(mode!=2||dt<=0) return;
    for(const auto& hit:pending) {
        auto i=std::find_if(samples.begin(),samples.end(),[&](const Snapshot& s){return s.id==hit.id&&s.identity==hit.identity;});
        if(i!=samples.end()&&i->visible) simulation.AddHit(hit,settings);
    }
    pending.clear();
    const auto commands=simulation.Tick(samples,dt,settings);
    // World mutation is performed after enumeration, not inside TakeDamage or pose hooks.
    int spawns=0;
    for(const auto& command:commands) {
        if(command.kind==Command::PoolStop) {
            runtime::StopAnimation(command.effect);
            replay::RecordFreeze(now,command.effect);
        } else {
            Vec3 ground; bool ok=false; replay::Placement placement{};
            const bool trail=command.kind==Command::Drop;
            if(trail) ++trailRequested;
            // For a living character start at ankle/knee height rather than chest/arm;
            // this avoids the ray hitting cover above the actual floor.
            const Vec3 rayStart=command.walkingRoot?command.position+Vec3{0,.35f,0}:command.position;
            if(spawns>=8) {
                if(trail) ++trailWorkRejected;
            } else if(runtime::Ground(command.identity,rayStart,&ground)
                && (!command.walkingRoot || std::fabs(ground.y-command.position.y)<=.55f)) {
                ++spawns;
                ok=runtime::Spawn(command.effect,command.kind==Command::PoolStart,command.directional,ground,command.direction,command.scale,settings.customPools,command.footprint,&placement);
                if(ok) replay::RecordSpawn(now,command.effect,ground,placement,command.targetScale,command.growthSeconds);
                if(trail) {
                    if(ok) {
                        ++trailPlaced;
                        if(trailPlaced<=20) api->Log("EWBS trail placed: human=%u effect=%u walking=%d footprint=%d",command.human,command.effect,int(command.walkingRoot),command.footprint);
                    }
                    else ++trailSpawnRejected;
                }
            } else if(trail) {
                ++trailFloorRejected;
                if(trailFloorRejected<=8) api->Log("EWBS trail floor rejected: human=%u root=%d pos=(%.2f %.2f %.2f)",command.human,int(command.walkingRoot),command.position.x,command.position.y,command.position.z);
            }
            if(trail && !ok) simulation.RejectDrop();
            if(command.kind==Command::PoolStart) {
                if(ok) {
                    runtime::StartAnimation(command.effect,now,command.targetScale,command.growthSeconds);
                    api->Log("EWBS automatic pool human=%u effect=%u target=%.3f duration=%.2f",command.human,command.effect,command.targetScale,command.growthSeconds);
                } else simulation.RejectPool(command.human,command.effect);
            }
        }
    }
    // Rate-limited diagnostics distinguish detection, movement, floor and native spawn
    // failures. Hidden detail is reported only when the explicit local-server option permits it.
    if(lastTrailReport<0 || now-lastTrailReport>=3000) {
        lastTrailReport=now;
        unsigned visible=0,injured=0,active=0,moving=0,root=0,listed=0,hiddenInjured=0,matched=0,serverInjured=0,unmatchedInjured=0;
        for(const auto& kv:serverSamples) {
            const auto& h=kv.second;
            if(h.injury!=Injury::Light&&h.injury!=Injury::Heavy) continue;
            ++serverInjured;
            if(std::none_of(samples.begin(),samples.end(),[&](const Snapshot& x){return x.id==h.id&&x.serverHealthValid;})) ++unmatchedInjured;
        }
        for(const auto& unit:samples) {
            if(unit.serverHealthValid) ++matched;
            if(unit.visible) ++visible;
            else if(!unit.hiddenTrail) continue;
            if(unit.injury!=Injury::Light && unit.injury!=Injury::Heavy) continue;
            ++injured; if(!unit.visible) ++hiddenInjured; if(unit.rootValid) ++root;
            auto it=simulation.Records().find(unit.id);
            if(it==simulation.Records().end()) continue;
            const auto& record=it->second;
            if(record.injuryBleedRemaining>0) ++active;
            if(record.trailSpeed>=.1f && record.trailSpeed<=50.f) ++moving;
            if(listed++<4) api->Log("EWBS trail unit: id=%u injury=%s hidden=%d server=%d hp=%.1f root=%d pose=%d speed=%.2f bleed=%.1fs tracking=%d",
                unit.id,unit.injury==Injury::Light?"light":"heavy",int(!unit.visible),int(unit.serverHealthValid),unit.serverHealth,int(unit.rootValid),int(unit.pose),record.trailSpeed,record.injuryBleedRemaining,int(record.trailValid));
        }
        api->Log("EWBS trail summary: enabled=%d visible=%u injured=%u root=%u active=%u moving=%u requested=%u placed=%u floorRejected=%u spawnRejected=%u frameRejected=%u budget=%d/%d server=%u matched=%u hiddenInjured=%u hiddenTrails=%d serverInjured=%u unmatchedInjured=%u",
            int(settings.trails),visible,injured,root,active,moving,trailRequested,trailPlaced,trailFloorRejected,trailSpawnRejected,trailWorkRejected,simulation.Drops(),settings.maxDrops,unsigned(serverSamples.size()),matched,hiddenInjured,int(allowHiddenTrails),serverInjured,unmatchedInjured);
    }
}
}
