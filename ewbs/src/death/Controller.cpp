#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Controller.h"
#include "Motion.h"
#include "dk2ml.hpp"
#include <unordered_set>
namespace ewbs::death {
namespace {
const DK2ML_API* api=nullptr;
std::vector<Event> recorded,loaded;
std::unordered_set<uint32_t> decided,probeReported,emergencyReported;
bool registered=false,running=false,local=false,replaying=false,on=false;
int chance=25,manualUntil=-1,frameNow=-1,lastLive=-1;
bool freshLive=true;
uint32_t seed=0;
int manualClip=0;
DWORD mainThread=0;
void Save(DK2ML_ReplayWriter* out,void*) {
    if(recorded.empty())return;
    auto bytes=Encode(recorded);
    auto ok=api->ReplayWrite(out,bytes.data(),bytes.size())==DK2ML_OK;
    api->Log("EWBS death replay %s: %u events",ok?"saved":"save failed",unsigned(recorded.size()));
}
void Load(const void* data,size_t size,void*) {
    bool ok=Decode(data,size,loaded);
    api->Log("EWBS death replay %s: %u events",ok?"loaded":"rejected invalid data",unsigned(loaded.size()));
}
// Called only by a compatible Euphoria bridge, synchronously after its pose writer.
int ApplyPose(Pose* p) {
    if(!p||!mainThread||GetCurrentThreadId()!=mainThread||!running||!ValidPose(*p))return 0;
    // A previous frame's mode is valid only for the same mission-time vicinity.
    if(frameNow<0||std::abs(p->timeMs-frameNow)>1000)return 0;
    if(replaying) {
        const Event* e=FindAt(loaded,p->id,p->timeMs);
        return e&&p->timeMs>=e->start&&Apply(*e,*p);
    }
    if(!local)return 0;
    const bool manual=manualUntil>=p->timeMs;
    const Event* previous=FindAt(recorded,p->id,p->timeMs);
    const bool repeat=previous&&manual&&Finished(*previous,p->timeMs)&&p->visible
        &&previous->hash==Hash(*p)&&previous->count==p->count&&recorded.size()<kEventLimit;
    if(previous&&!repeat){
        float effective=0;
        bool ok=Apply(*previous,*p,&effective);
        if(ok&&previous->legacy>=2&&!Finished(*previous,p->timeMs)&&effective<PlannedStrength(*previous,p->timeMs-previous->start)-.03f&&emergencyReported.insert(p->id).second)
            api->Log("EWBS death emergency contact clamp: id=%u clip=%s elapsed=%d planned=%.2f actual=%.2f",p->id,kClips[previous->clipId].name,p->timeMs-previous->start,PlannedStrength(*previous,p->timeMs-previous->start),effective);
        return ok;
    }
    if(manual&&probeReported.insert(p->id).second)
        api->Log("EWBS death probe candidate: id=%u settled=%d clearFloor=%d visible=%d nodes=%d repeat=%d",p->id,p->settled,p->clearFloor,p->visible,p->count,int(repeat));
    if((!on&&!manual)||(!repeat&&(!p->settled||!p->clearFloor))||!p->visible||recorded.size()>=kEventLimit)return 0;
    if(!manual&&!decided.insert(p->id).second)return 0;
    if(!manual&&!Roll(seed,p->id,chance))return 0;
    Pose source=*p;
    if(repeat){
        // Restart from the exact settled baseline, including stored static contacts,
        // even if Euphoria has already removed this corpse from its physics list.
        std::memcpy(source.world,previous->world,sizeof(source.world));
        source.planeCount=previous->planeCount;std::memcpy(source.planes,previous->planes,sizeof(source.planes));
    }
    int selected=manual?manualClip:Choose(*p,seed);
    DWORD planStart=GetTickCount();
    Event e=Capture(source,selected);
    DWORD planMs=GetTickCount()-planStart;
    if(!ValidEvent(e)||!Apply(e,*p))return 0;
    decided.insert(p->id);recorded.push_back(e);emergencyReported.erase(p->id);
    if(manual){manualUntil=-1;manualClip=(manualClip+1)%kClipCount;}
    api->Log("EWBS death animation started: id=%u t=%dms nodes=%d manual=%d clip=%s match=%.2f strength=%.2f planes=%d repeat=%d",p->id,p->timeMs,p->count,int(manual),kClips[e.clipId].name,Match(source,e.clipId),e.strength,e.planeCount,int(repeat));
    if(e.planCount){
        for(int g=0;g<kGroups;g++){
            auto curve=RegionCurve(e,g);
            auto limits=std::minmax_element(curve,curve+e.planCount);
            api->Log("EWBS death regional plan: id=%u clip=%s group=%s min=%.2f max=%.2f samples=%d prepareMs=%u",p->id,kClips[e.clipId].name,kGroupNames[g],*limits.first,*limits.second,e.planCount,unsigned(planMs));
        }
    }
    return 1;
}
int WantsFallback(){
    return mainThread&&GetCurrentThreadId()==mainThread&&running&&
        (replaying?!loaded.empty():local&&!recorded.empty());
}
int HasEvent(uint32_t id,int32_t now){
    if(!WantsFallback())return 0;
    const Event* e=FindAt(replaying?loaded:recorded,id,now);
    return e&&now>=e->start;
}
const Bridge bridge{sizeof(Bridge),WantsFallback,HasEvent,ApplyPose};
}
void Init(const DK2ML_API* a) {
    api=a;
    registered=dk2ml::AddReplayData(api,"ewbs.deathpose",Save,Load);
    bool published=api->PublishInterface(kInterface,2,&bridge)==DK2ML_OK;
    api->Log("EWBS death animation bridge %s; replay %s",published?"published (requires companion Euphoria build)":"unavailable",registered?"registered":"unavailable");
}
void Reset(){
    // Keep recordings until the next actual live frame; replay save/load can interleave with MAP_LOADED.
    freshLive=true;lastLive=-1;decided.clear();probeReported.clear();emergencyReported.clear();manualUntil=-1;frameNow=-1;running=false;
    seed=GetTickCount(); // live only; replay uses stored event, never rerolls
}
void Frame(bool active,bool l,bool r,bool enabled,int percent,bool manualPressed,int now){
    mainThread=GetCurrentThreadId();running=active;local=l;replaying=r;on=enabled;chance=std::clamp(percent,0,100);frameNow=now;
    if(active&&l){
        if(freshLive||(lastLive>=0&&now<lastLive)){recorded.clear();decided.clear();emergencyReported.clear();freshLive=false;seed=GetTickCount();}
        lastLive=now;
    }
    if(active&&l&&manualPressed){
        manualUntil=now+5000;probeReported.clear();
        api->Log("EWBS death animation probe: waiting up to 5 game seconds for eligible settled enemy (or finished previous clip) (clip=%s)",kClips[manualClip].name);
    }
    if(active&&l&&manualUntil>=0&&now>manualUntil){
        manualUntil=-1;api->Log("EWBS death animation probe expired: no eligible settled enemy / companion bridge inactive");
    }
    if(!active||!l)manualUntil=-1;
}
}
