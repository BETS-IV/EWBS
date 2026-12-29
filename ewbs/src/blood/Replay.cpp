#include "Replay.h"
#include "../compat/Runtime.h"
#include "dk2ml.hpp"
#include <unordered_set>

namespace ewbs::blood::replay {
namespace {
const DK2ML_API* api=nullptr;
bool registered=false;
std::vector<Mark> recording,loaded;
std::unordered_set<uint32_t> rejected;
bool freshLive=true,clearPlayback=true,catchup=true;
int lastLive=-1,lastPlayback=-1;
void Save(DK2ML_ReplayWriter* out,void*) {
    // Do not reserialize playback or clear recording here: immediate Watch Replay
    // may save inside replay start, after another callback has begun loading.
    auto bytes=Encode(recording);
    if(bytes.empty()) return;
    const auto ok=api->ReplayWrite(out,bytes.data(),bytes.size())==DK2ML_OK;
    api->Log("EWBS replay %s: %u marks, %u bytes",ok?"saved":"save failed",unsigned(recording.size()),unsigned(bytes.size()));
}
void Load(const void* data,size_t size,void*) {
    const bool valid=Decode(data,size,loaded);
    clearPlayback=true;catchup=true;lastPlayback=-1;rejected.clear();
    api->Log("EWBS replay %s: %u marks",valid?"loaded":size?"rejected invalid data":"has no EWBS data",unsigned(loaded.size()));
}
}
bool Init(const DK2ML_API* a) {
    api=a;
    registered=dk2ml::AddReplayData(api,"ewbs.groundmarks",Save,Load);
    api->Log("EWBS replay recording: %s",registered?"registered":"unavailable; live effects unchanged");
    return registered;
}
void MapReset() {
    // MAP_LOADED and ReplayData::load may arrive in either order.
    // Native map teardown owns existing marks; the loaded tape must survive.
    freshLive=true;lastLive=-1;
    clearPlayback=true;catchup=true;lastPlayback=-1;rejected.clear();
}
void LiveFrame(int now) {
    if(freshLive || (lastLive>=0&&now<lastLive)) {
        recording.clear();freshLive=false;
    }
    lastLive=now;
}
void RecordSpawn(int now,uint32_t id,Vec3 ground,Placement p,float target,float seconds) {
    if(!registered || recording.size()>=kMaxMarks) return;
    Mark m{id,now,-1,p.art,ground,p.yaw,p.scale,p.scale,0.f};
    if(IsPool(p.art)) {m.target=std::clamp(target,p.scale,1.f);m.seconds=std::max(.1f,seconds);}
    if(!Valid(m) || (!recording.empty()&&now<recording.back().startMs)) return;
    recording.push_back(m);
}
void RecordFreeze(int now,uint32_t id) {
    auto it=std::find_if(recording.begin(),recording.end(),[&](const Mark& m){return m.id==id;});
    if(it!=recording.end()&&IsPool(it->art)&&it->stopMs<0&&now>=it->startMs) it->stopMs=now;
}
void PlaybackFrame(int now) {
    if(!registered || now<0 || now>kMaxTime || (!clearPlayback&&!catchup&&now==lastPlayback)) return;
    // No live simulation, damage hooks, ground rays or random decisions in playback.
    // Reconcile with the actual client entity list, including engine-driven deletion.
    runtime::BeginFrame({});
    if(clearPlayback) {
        runtime::RemoveAllEffects();
        clearPlayback=false;
        rejected.clear();
    }
    if(lastPlayback>=0 && now<lastPlayback) {
        rejected.clear();
        api->Log("EWBS replay rewind: %d -> %d ms",lastPlayback,now);
    }
    lastPlayback=now;
    catchup=false;
    unsigned spawned=0,attempted=0;
    // Remove future marks before creating earlier marks if playback has sought backwards.
    for(const auto& m:loaded)
        if(m.startMs>now&&runtime::HasEffect(m.id)) runtime::RemoveProbe(m.id);
    for(const auto& m:loaded) {
        if(m.startMs>now) break; // validated time order
        if(runtime::HasEffect(m.id)) {
            if(IsPool(m.art)) runtime::Grow(m.id,ScaleAt(m,now));
            continue;
        }
        if(rejected.count(m.id)) continue;
        if(runtime::DeletingEffect(m.id)||attempted>=8) {
            catchup=true;continue; // bounded work, including while paused after a seek
        }
        ++attempted;
        if(runtime::SpawnRecorded(m.id,m.art,m.ground,m.yaw,ScaleAt(m,now))) {
            ++spawned;
        } else {
            rejected.insert(m.id);
            api->Log("EWBS replay mark skipped: id=%u art=%u",m.id,m.art);
        }
    }
    if(spawned) api->Log("EWBS replay placed %u marks at t=%d ms",spawned,now);
}
}
