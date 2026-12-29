#include "../src/blood/Replay.h"
#include "../src/compat/Runtime.h"
#include <cassert>
#include <iostream>
#include <unordered_map>
#include <limits>
using namespace ewbs;
using namespace ewbs::blood::replay;
struct DK2ML_ReplayWriter { std::vector<uint8_t> bytes; };
static DK2ML_ReplayData cb{};
static DK2ML_Status Register(const DK2ML_ReplayData* d) {cb=*d;return DK2ML_OK;}
static DK2ML_Status Write(DK2ML_ReplayWriter* w,const void* p,size_t n) {
    const auto* b=static_cast<const uint8_t*>(p);w->bytes.insert(w->bytes.end(),b,b+n);return DK2ML_OK;
}
static void Log(const char*,...) {}
struct Fake {uint32_t art;Vec3 ground;float yaw,scale;};
static std::unordered_map<uint32_t,Fake> active;
static std::unordered_set<uint32_t> pending;
namespace ewbs::runtime {
void BeginFrame(const std::vector<void*>&) { pending.clear(); }
void RemoveAllEffects() {for(const auto& kv:active) pending.insert(kv.first);active.clear();}
bool HasEffect(uint32_t id) {return active.count(id)!=0;}
bool DeletingEffect(uint32_t id) {return pending.count(id)!=0;}
bool RemoveProbe(uint32_t id) {if(!active.erase(id)) return false;pending.insert(id);return true;}
bool SpawnRecorded(uint32_t id,uint32_t art,Vec3 ground,float yaw,float scale) {
    assert(!active.count(id)&&!pending.count(id));active[id]={art,ground,yaw,scale};return true;
}
bool Grow(uint32_t id,float scale) {active.at(id).scale=scale;return true;}
}
int main() {
    DK2ML_API api{};api.structSize=sizeof(api);api.AddReplayData=Register;api.ReplayWrite=Write;api.Log=Log;
    assert(Init(&api)&&std::string(cb.key)=="ewbs.groundmarks");
    LiveFrame(0);
    RecordSpawn(1000,1,{2,.022f,3},{4,1.2f,.045f},.5f,8.f);
    RecordSpawn(2000,2,{3,.022f,3},{kSplatFirst+2,2.f,.4f},0,0);
    RecordFreeze(3500,1);
    RecordSpawn(5000,3,{4,.022f,3},{kFootFirst+3,-1.f,.18f},0,0);
    DK2ML_ReplayWriter w;cb.save(&w,cb.user);
    std::vector<Mark> marks;
    assert(Decode(w.bytes.data(),w.bytes.size(),marks)&&marks.size()==3);
    assert(marks[0].startMs==1000&&marks[0].stopMs==3500&&marks[2].art==kFootFirst+3);
    const float frozen=ScaleAt(marks[0],3500);assert(frozen>.045f&&frozen<.5f);
    assert(ScaleAt(marks[0],9000)==frozen);
    // Load before MAP_LOADED, and save again: the two buffers must not erase each other.
    cb.load(w.bytes.data(),w.bytes.size(),cb.user);MapReset();
    DK2ML_ReplayWriter immediate;cb.save(&immediate,cb.user);assert(immediate.bytes==w.bytes);
    PlaybackFrame(0);assert(active.empty());
    PlaybackFrame(1000);assert(active.size()==1&&active.at(1).scale==.045f);
    PlaybackFrame(2000);assert(active.size()==2&&active.at(1).scale>.045f&&active.at(2).art==kSplatFirst+2);
    PlaybackFrame(9000);assert(active.size()==3&&active.at(1).scale==frozen&&active.at(3).yaw==-1.f);
    PlaybackFrame(1500);assert(active.size()==1&&active.at(1).scale<frozen);
    PlaybackFrame(9000);assert(active.size()==3&&active.at(1).scale==frozen);
    // Loading a different recording after MAP_LOADED creates its own timeline; no duplicates.
    active.clear();MapReset();cb.load(w.bytes.data(),w.bytes.size(),cb.user);PlaybackFrame(9000);
    assert(active.size()==3);
    // Old replay: no section, no invented EWBS effects.
    cb.load(nullptr,0,cb.user);PlaybackFrame(9000);assert(active.empty());
    // Validate malicious/corrupt bytes before any native calls.
    auto bad=marks;bad[0].art=999;auto bytes=Encode(bad);assert(!Decode(bytes.data(),bytes.size(),marks)&&marks.empty());
    assert(!Decode(w.bytes.data(),w.bytes.size()-1,marks));
    assert(Decode(w.bytes.data(),w.bytes.size(),marks));bad=marks;bad[1].id=bad[0].id;bytes=Encode(bad);
    assert(!Decode(bytes.data(),bytes.size(),marks));
    assert(Decode(w.bytes.data(),w.bytes.size(),marks));bad=marks;bad[0].ground.x=std::numeric_limits<float>::quiet_NaN();bytes=Encode(bad);
    assert(!Decode(bytes.data(),bytes.size(),marks));
    // Jump forward into a large recorded timeline, finish even if game time is paused.
    std::vector<Mark> many;
    for(uint32_t i=1;i<=20;++i) many.push_back({i,10,-1,kSplatFirst,{float(i),0,0},0,.2f,.2f,0});
    bytes=Encode(many);cb.load(bytes.data(),bytes.size(),cb.user);
    PlaybackFrame(10); assert(active.size()==8);
    PlaybackFrame(10); assert(active.size()==16);
    PlaybackFrame(10); assert(active.size()==20);
    PlaybackFrame(0);assert(active.empty());
    // A real new live mission clears the old recording, not when replay loads.
    LiveFrame(0); DK2ML_ReplayWriter fresh;cb.save(&fresh,cb.user);assert(fresh.bytes.empty());
    std::cout<<"EWBS replay serialization/playback tests passed\n";
}
