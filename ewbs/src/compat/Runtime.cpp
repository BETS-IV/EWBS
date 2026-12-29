#include "Runtime.h"
#include "dk2ml.hpp"
#include <unordered_map>
#include <unordered_set>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <locale>
#include <iomanip>
namespace ewbs::runtime {
namespace {
using dk2ml::Optional;
struct Mat3 { float m[3][3]; };
// Decorated signatures and parameter names inspected in the supplied v116 PDB.
// Matching executable (RSDS GUID/age match) confirms CreateRuntimeEntity allocates and links,
// but the caller must invoke Init explicitly. UpdateEntitites performs deferred deletion.
// R2/R4: all game offsets and enum values resolved, no patches.
dk2ml::Fn<void*(void*,const char*,const void*,bool)> Create{"?CreateRuntimeEntity@GameClient@@QEAAPEAVEntity_Client@@PEBDPEBVXMLElement@tinyxml2@@_N@Z",Optional};
dk2ml::Fn<void(void*,const Vec3*,const Mat3*,float)> Transform{"?SetTransform@Entity_Common@@QEAAXAEBVVector3@@AEBVMatrix3@@M@Z",Optional};
dk2ml::Fn<const void*(void*,const char*)> GetTemplate{"?GetEntity@ObjectLibrary@@QEAAPEBVEntity_Template@@PEBD@Z",Optional};
dk2ml::Global<void*> Library{"?g_pObjectLibrary@@3PEAVObjectLibrary@@EA",Optional};
dk2ml::Fn<void(void*)> InitBasic{"?Init@Entity_Client@@UEAAXXZ",Optional};
dk2ml::Fn<void(void*)> InitDecal{"?Init@Decal_Client@@UEAAXXZ",Optional};
// Verified on both BasicEntity_Client and Decal_Client vtables in the matching executable.
// Never invoke an arbitrary virtual function: compare the slot against resolved symbols.
constexpr size_t kVerifiedInitSlot=7;
dk2ml::Fn<bool(const void*,const void*,void*)> Cast{"CollisionWorld::RaycastClosestHit",Optional};
dk2ml::Field<const void*> Collision{"GameCommon","m_pCollisionWorld",Optional};
dk2ml::Field<uint32_t> ColId{"Entity_Common","m_collisionEntityIndex",Optional};
dk2ml::Field<const void*> Template{"Entity_Common","m_pTemplate",Optional};
dk2ml::Field<uint32_t> Id{"Entity_Common","m_id",Optional};
dk2ml::Field<uint8_t> Entities{"GameClient","m_entities",Optional};
dk2ml::Field<void*> Head{"LinkedList<Entity_Client>","head",Optional};
dk2ml::Field<void*> Next{"LinkedList<Entity_Client>","next",Optional};
dk2ml::Field<void*> Owner{"LinkedList<Entity_Client>","owner",Optional};
dk2ml::Field<Vec3> Origin{"CollisionWorld::sRaycastParams","origin",Optional};
dk2ml::Field<Vec3> Dir{"CollisionWorld::sRaycastParams","unitDir",Optional};
dk2ml::Field<float> Dist{"CollisionWorld::sRaycastParams","distance",Optional};
dk2ml::Field<uint32_t> Flags{"CollisionWorld::sRaycastParams","flags",Optional};
dk2ml::Field<uint32_t> Ignore{"CollisionWorld::sRaycastParams","ignoreEntity",Optional};
dk2ml::Field<void*> Filter{"CollisionWorld::sRaycastParams","pFilterCallback",Optional};
dk2ml::Field<Vec3> Position{"CollisionWorld::sRaycastResult","position",Optional};
dk2ml::Field<Vec3> Normal{"CollisionWorld::sRaycastResult","normal",Optional};
dk2ml::Field<const void*> ResultEntity{"CollisionWorld::sRaycastResult","pEntity",Optional};
dk2ml::Enum Solid{"eCollisionFlags","COL_SOLID",Optional};
dk2ml::Enum Block{"eCollisionFlags","COL_MOVEMENT_BLOCK",Optional};
dk2ml::TypeSize ParamsSize{"CollisionWorld::sRaycastParams",Optional};
dk2ml::TypeSize ResultSize{"CollisionWorld::sRaycastResult",Optional};
dk2ml::TypeSize MatSize{"Matrix3",Optional};
dk2ml::Global<bool> DecalsDirty{"?s_anyDecalsChanged@Decal_Client@@2_NA",Optional};
// v116 PDB TPI and S_LOCAL records: XMLDocument is an engine-owned tinyxml2 object.
// Construct it with the engine's ctor, supply map-style attributes *before* entity Init,
// then destroy the temporary document with the matching engine dtor. No CRT heap crossing.
dk2ml::TypeSize XmlDocSize{"tinyxml2::XMLDocument",Optional};
dk2ml::Enum XmlWhitespace{"tinyxml2::Whitespace","PRESERVE_WHITESPACE",Optional};
dk2ml::Fn<void*(void*,bool,int)> XmlDocCtor{"??0XMLDocument@tinyxml2@@QEAA@_NW4Whitespace@1@@Z",Optional};
dk2ml::Fn<void(void*)> XmlDocDtor{"??1XMLDocument@tinyxml2@@UEAA@XZ",Optional};
dk2ml::Fn<void*(void*,const char*)> XmlNewElement{"?NewElement@XMLDocument@tinyxml2@@QEAAPEAVXMLElement@2@PEBD@Z",Optional};
dk2ml::Fn<void*(void*,void*)> XmlInsert{"?InsertEndChild@XMLNode@tinyxml2@@QEAAPEAV12@PEAV12@@Z",Optional};
dk2ml::Fn<void(void*,const char*,const char*)> XmlAttr{"?SetAttribute@XMLElement@tinyxml2@@QEAAXPEBD0@Z",Optional};
// Read-only render-state telemetry. Names and types match supplied PDB.
dk2ml::Field<Vec3> EntityOrigin{"Entity_Common","m_origin",Optional};
dk2ml::Field<float> EntityScale{"Entity_Common","m_scale",Optional};
dk2ml::Field<uint32_t> EntityFlags{"Entity_Common","m_flags",Optional};
dk2ml::Field<int> AutoDelete{"Entity_Common","m_timeToAutoDelete",Optional};
dk2ml::Field<Vec3> BoundsMin{"Entity_Common","m_minWorld",Optional};
dk2ml::Field<Vec3> BoundsMax{"Entity_Common","m_maxWorld",Optional};
dk2ml::Field<bool> Hidden{"Entity_Client","m_bHiddenInFOW",Optional};
dk2ml::Field<void*> Render2D{"Entity_Client","m_pRenderObject2D",Optional};
dk2ml::Enum DeleteFlag{"Entity_Common::eEntityFlags","EF_DELETE_ME",Optional};
dk2ml::Field<uint8_t> RenderObjects{"Entity_Client","m_renderObjects",Optional};
dk2ml::Field<int> RenderCount{"List<unsigned int>","m_elements",Optional};
dk2ml::TypeSize RenderListSize{"List<unsigned int>",Optional};

const DK2ML_API* api=nullptr;
bool ready=false,failed=false,xmlReady=false,telemetryReady=false;
constexpr uint32_t kProbeMin=0xfffffff0u;
constexpr size_t kXmlStorage=4096;
struct Handle { void* ptr; uint32_t id; const void* tmpl; Vec3 position; Mat3 rotation; float size; bool pool; bool basic; int lastReport=-1; };
std::unordered_map<uint32_t,Handle> effects;
struct Animation { int start; float initial,maximum,seconds; };
std::unordered_map<uint32_t,Animation> animations;
int lastAnimation=-1;
bool artScanned=false;
const char* customNames[]={"EWBS Pool 01","EWBS Pool 02","EWBS Pool 03","EWBS Pool 04","EWBS Pool 05","EWBS Pool 06","EWBS Pool 07","EWBS Pool 08","EWBS Pool 09","EWBS Pool 10","EWBS Pool 11","EWBS Pool 12","EWBS Pool 13"};
const char* footNames[]={"EWBS Foot 01","EWBS Foot 02","EWBS Foot 03","EWBS Foot 04"};
std::vector<const char*> availablePools;
bool availableFeet[4]={};
struct PendingDelete { Handle handle; int time; bool warned=false; };
std::unordered_map<uint32_t,PendingDelete> deleting;
std::unordered_set<const void*> humanTemplates;
std::unordered_set<void*> currentHumans;
std::unordered_set<void*> live;
int rays=0;
unsigned trailTelemetry=0;
int FilterRay(const void* entity,unsigned flags,void*) {
    if (entity && humanTemplates.count(Template(entity))) return 0;
    return flags & static_cast<unsigned>(Solid.Get()|Block.Get()) ? 2 : 0;
}
template<class F> bool Fits(const F& f,unsigned bytes,unsigned total) {
    return f.Resolved() && static_cast<unsigned>(f.Offset())<=total && bytes<=total-static_cast<unsigned>(f.Offset());
}
void RefreshLive() {
    live.clear();
    auto* c=static_cast<char*>(game::Client()); if(!c) return;
    void* list=c+Entities.Offset(); void* head=Head(list);
    int guard=0;
    for(void* n=Next(list);n&&n!=head&&guard++<65536;n=Next(n)) {
        if(void* p=Owner(n)) live.insert(p);
    }
}
bool Valid(const Handle& h) { return live.count(h.ptr) && Id(h.ptr)==h.id && Template(h.ptr)==h.tmpl; }
void Report(uint32_t effect,const Handle& h,const char* stage) {
    if(!telemetryReady || !Valid(h)) return;
    const Vec3 p=EntityOrigin(h.ptr),lo=BoundsMin(h.ptr),hi=BoundsMax(h.ptr);
    const auto* list=static_cast<const char*>(h.ptr)+RenderObjects.Offset();
    api->Log("EWBS native state #%u %s: id=%u targetScale=%.3f actualScale=%.3f pos=(%.3f %.3f %.3f) aabb=(%.3f %.3f %.3f) renderObjects=%d render2D=%d hidden=%d flags=0x%08x autoDelete=%d",effect,stage,h.id,h.size,EntityScale(h.ptr),p.x,p.y,p.z,hi.x-lo.x,hi.y-lo.y,hi.z-lo.z,RenderCount(list),int(Render2D(h.ptr)!=nullptr),int(Hidden(h.ptr)),EntityFlags(h.ptr),AutoDelete(h.ptr));
}
void* CreatePlaced(const char* name,Vec3 position,const Mat3& rot,float scale) {
    // bClientSideEntity=true reserves a client-side ID for the local cosmetic object.
    if(!xmlReady) {
        api->Log("EWBS native spawn: XML bindings missing; using null element + clientSide=true");
        return Create(game::Client(),name,nullptr,true);
    }
    // XMLDocument's actual size is resolved from PDB at init (888 bytes on supplied build).
    // Storage is plugin-owned; tinyxml2's dynamic allocations are constructed/freed by game functions.
    alignas(16) static unsigned char document[kXmlStorage];
    std::memset(document,0,sizeof(document));
    XmlDocCtor(document,true,static_cast<int>(XmlWhitespace.Get()));
    void* e=XmlNewElement(document,"Entity");
    if(!e || !XmlInsert(document,e)) {
        XmlDocDtor(document);
        return nullptr;
    }
    // The game's own map Entity schema uses position/rotation/scale attributes.
    // Classic locale keeps decimal points independent of the Windows locale.
    std::ostringstream pos,rotation,sc;
    pos.imbue(std::locale::classic()); rotation.imbue(std::locale::classic()); sc.imbue(std::locale::classic());
    pos<<std::fixed<<std::setprecision(6)<<position.x<<" "<<position.y<<" "<<position.z;
    rotation<<std::fixed<<std::setprecision(6);
    for(int i=0;i<3;++i) for(int j=0;j<3;++j) { if(i||j) rotation<<" "; rotation<<rot.m[i][j]; }
    sc<<std::fixed<<std::setprecision(6)<<scale;
    const std::string p=pos.str(),r=rotation.str(),ss=sc.str();
    XmlAttr(e,"template",name); XmlAttr(e,"pos",p.c_str()); XmlAttr(e,"rot",r.c_str()); XmlAttr(e,"scale",ss.c_str());
    // SerializeXMLRead is expected to consume this synchronously; probe verifies behavior.
    void* out=Create(game::Client(),name,e,true);
    XmlDocDtor(document);
    return out;
}
bool Fail(const char* why) {
    if(!failed) api->Log("EWBS native rendering halted for this mission: %s",why);
    failed=true; return false;
}
void Place(Handle& h,float scale) {
    // Stable storage for reference arguments; game consumes them synchronously (R15).
    static Vec3 pos; static Mat3 matrix;
    pos=h.position; matrix=h.rotation;
    Transform(h.ptr,&pos,&matrix,scale); h.size=scale;
    if (!h.basic && DecalsDirty.Resolved()) *DecalsDirty=true;
}
}
bool Ready(const DK2ML_API* a) {
    api=a;
    const unsigned p=ParamsSize.Get(),r=ResultSize.Get();
    ready=Create && Transform && InitBasic && InitDecal && Cast && AutoDelete.Resolved() && DeleteFlag.Resolved() && DeleteFlag.Get()==1 && Collision.Resolved() && ColId.Resolved() && Template.Resolved() && Id.Resolved() &&
        Entities.Resolved() && Head.Resolved() && Next.Resolved() && Owner.Resolved() &&
        Solid.Resolved() && Block.Resolved() && MatSize.Get()==sizeof(Mat3) && p>0&&p<=256&&r>0&&r<=256 &&
        Fits(Origin,sizeof(Vec3),p)&&Fits(Dir,sizeof(Vec3),p)&&Fits(Dist,4,p)&&Fits(Flags,4,p)&&Fits(Ignore,4,p)&&
        Fits(Filter,sizeof(void*),p)&&Fits(Position,sizeof(Vec3),r)&&Fits(Normal,sizeof(Vec3),r)&&Fits(ResultEntity,sizeof(void*),r);
    xmlReady=XmlDocCtor && XmlDocDtor && XmlNewElement && XmlInsert && XmlAttr && XmlWhitespace.Resolved()
        && XmlDocSize.Get()>0 && XmlDocSize.Get()<=kXmlStorage;
    telemetryReady=EntityOrigin.Resolved() && EntityScale.Resolved() && EntityFlags.Resolved() && AutoDelete.Resolved()
        && BoundsMin.Resolved() && BoundsMax.Resolved() && Hidden.Resolved() && Render2D.Resolved() && RenderObjects.Resolved()
        && Fits(RenderCount,sizeof(int),RenderListSize.Get());
    api->Log("EWBS native candidates: %s, init=%s, timer cleanup=%s, decal rebuild=%s, XML placement=%s (docSize=%u), telemetry=%s",ready?"resolved":"disabled",
             (InitBasic && InitDecal)?"resolved":"missing",(AutoDelete.Resolved() && DeleteFlag.Resolved() && DeleteFlag.Get()==1)?"resolved":"missing",DecalsDirty.Resolved()?"resolved":"missing",xmlReady?"resolved":"unavailable",XmlDocSize.Get(),telemetryReady?"resolved":"unavailable");
    return ready;
}
void Reset() { effects.clear(); animations.clear(); lastAnimation=-1; artScanned=false; availablePools.clear(); for(auto& f:availableFeet) f=false; deleting.clear(); live.clear(); currentHumans.clear(); humanTemplates.clear(); failed=false; rays=0; trailTelemetry=0; }
void BeginFrame(const std::vector<void*>& humans) {
    // Continue observing cleanup even if a later spawn disabled the backend.
    if(!ready) return;
    rays=0; currentHumans.clear(); humanTemplates.clear();
    for(void* h:humans) { currentHumans.insert(h); if(auto* t=Template(h)) humanTemplates.insert(t); }
    RefreshLive();
    const int now=game::TimeMs();
    for(auto it=effects.begin();it!=effects.end();) {
        if(!Valid(it->second)) {
            if(it->first>=kProbeMin) api->Log("EWBS native probe #%u disappeared from client entity list",it->first);
            it=effects.erase(it);
        } else {
            auto& h=it->second;
            if(it->first>=kProbeMin && (h.lastReport<0 || now-h.lastReport>=1000)) {
                Report(it->first,h,"live"); h.lastReport=now;
            }
            ++it;
        }
    }
    for(auto it=deleting.begin();it!=deleting.end();) {
        if(!Valid(it->second.handle)) {
            if(it->first>=kProbeMin) api->Log("EWBS probe cleanup confirmed #%u absent from live entity list",it->first);
            it=deleting.erase(it);
        } else {
            if(!it->second.warned && now-it->second.time>=1500) {
                api->Log("EWBS cleanup #%u still in live entity list after 1.5s",it->first);
                Report(it->first,it->second.handle,"still present after cleanup");
                it->second.warned=true;
            }
            ++it;
        }
    }
}
bool Ground(uintptr_t human,Vec3 from,Vec3* out) {
    if(!ready||failed||++rays>32||!blood::Finite(from)) return false;
    auto* c=game::Client(); if(!c) return false;
    const void* cw=Collision(c); if(!cw) return false;
    alignas(16) static unsigned char p[256],r[256];
    std::memset(p,0,sizeof(p)); std::memset(r,0,sizeof(r));
    Origin(p)=from+Vec3{0,.12f,0}; Dir(p)={0,-1,0}; Dist(p)=2.6f;
    Flags(p)=static_cast<uint32_t>(Solid.Get()|Block.Get());
    void* h=reinterpret_cast<void*>(human);
    if(!currentHumans.count(h)) return false;
    Ignore(p)=ColId(h); Filter(p)=reinterpret_cast<void*>(&FilterRay);
    if(!Cast(cw,p,r)) return false;
    const void* entity=ResultEntity(r);
    if(entity && humanTemplates.count(Template(entity))) return false;
    const Vec3 point=Position(r),normal=Normal(r);
    if(!blood::Finite(point)||!blood::Finite(normal)||normal.y<.8f) return false;
    *out=point+Vec3{0,.022f,0}; return true;
}
namespace {
const char* ArtName(uint32_t art) {
    using namespace blood::replay;
    static const char* splats[]={"Decal Blood Splatter 1","Decal Blood Splatter 2","Decal Blood Splatter 3","Decal Blood Splatter 4","Decal Blood Splatter 5","Decal Blood Splatter 6","Decal Blood Splatter 7","Decal Blood Splatter 8"};
    static const char* streaks[]={"Decal Blood Directional 1","Decal Blood Directional 2","Decal Blood Directional 3","Decal Blood Directional 4"};
    if(art==kScorch) return "Blood Scorch Mark";
    if(art>=kPoolFirst&&art<=kPoolLast) return customNames[art-kPoolFirst];
    if(art>=kSplatFirst&&art<=kSplatLast) return splats[art-kSplatFirst];
    if(art>=kStreakFirst&&art<=kStreakLast) return streaks[art-kStreakFirst];
    if(art>=kFootFirst&&art<=kFootLast) return footNames[art-kFootFirst];
    return nullptr;
}
void ScanArt() {
    if(artScanned) return;
    artScanned=true;
    if(GetTemplate && Library.Resolved() && *Library) {
        for(const char* n:customNames) if(GetTemplate(*Library,n)) availablePools.push_back(n);
        for(int i=0;i<4;++i) availableFeet[i]=GetTemplate(*Library,footNames[i])!=nullptr;
    }
    api->Log("EWBS pool art: %u/13 custom templates resolved; footprints %d/4",
        unsigned(availablePools.size()),int(availableFeet[0])+int(availableFeet[1])+int(availableFeet[2])+int(availableFeet[3]));
}
bool SpawnArt(uint32_t effect,uint32_t art,Vec3 ground,float yaw,float scale) {
    using namespace blood::replay;
    if(!ready||failed||effects.count(effect)||deleting.count(effect)||effects.size()>=200||!blood::Finite(ground)||!std::isfinite(yaw)) return false;
    const char* name=ArtName(art);
    if(!name) return false;
    const bool pool=IsPool(art),basic=pool||art>=kFootFirst;
    if(!basic&&!DecalsDirty.Resolved()) return false;
    const float cs=std::cos(yaw),sn=std::sin(yaw);
    scale=std::clamp(scale,.025f,1.f);
    const Mat3 rotation={{{cs,0,sn},{0,1,0},{-sn,0,cs}}};
    api->Log("EWBS spawn request #%u '%s' at %.2f %.2f %.2f scale %.3f clientSide=true XML=%d",effect,name,ground.x,ground.y,ground.z,scale,int(xmlReady));
    void* ptr=CreatePlaced(name,ground,rotation,scale);
    if(!ptr) return Fail("CreateRuntimeEntity returned null");
    RefreshLive();
    if(!live.count(ptr)) return Fail("spawned entity not in client entity list");
    Handle handle{ptr,Id(ptr),Template(ptr),ground,rotation,scale,pool,basic};
    if(!handle.tmpl) return Fail("spawned entity has no template");
    // The game's normal callers use Create -> placement -> virtual Init.
    // Matching executable confirms slot 7 is Init; allow only the expected concrete targets.
    const auto vtable=*reinterpret_cast<void* const* const*>(ptr);
    const void* init=vtable ? vtable[kVerifiedInitSlot] : nullptr;
    const bool expected=basic ? init==InitBasic.Address() : init==InitDecal.Address();
    if(!expected) {
        // Do not call an unrecognized virtual method. Expire only our newly created object.
        AutoDelete(ptr)=0;
        api->Log("EWBS native Init rejected #%u: expected %s but actual target differs",effect,basic?"Entity_Client::Init":"Decal_Client::Init");
        return Fail("unexpected cosmetic type or vtable layout");
    }
    if(effect>=kProbeMin) Report(effect,handle,"after Create");
    // Apply initial placement before Init; decal Init caches projector geometry from the actual scale.
    if(!xmlReady || !telemetryReady || blood::Distance(EntityOrigin(ptr),ground)>.005f ||
       std::fabs(EntityScale(ptr)-scale)>.005f) Place(handle,scale);
    api->Log("EWBS native Init #%u: %s",effect,basic?"Entity_Client::Init":"Decal_Client::Init");
    if(basic) InitBasic(ptr); else InitDecal(ptr);
    // Decal_Init initializes the atlas projection; the render cache must rebuild afterward.
    if(!basic && DecalsDirty.Resolved()) *DecalsDirty=true;
    if(effect>=kProbeMin) Report(effect,handle,"after Init");
    if(telemetryReady) {
        const auto* list=static_cast<const char*>(ptr)+RenderObjects.Offset();
        if((basic && RenderCount(list)==0 && !Render2D(ptr)) || (!basic && !Render2D(ptr))) {
            AutoDelete(ptr)=0;
            return Fail("Init produced no expected render object");
        }
    }
    effects.emplace(effect,handle);
    if(!pool && effect<kProbeMin && trailTelemetry<6) { ++trailTelemetry; Report(effect,handle,"automatic trail after Init"); }
    api->Log("EWBS spawn placed #%u runtime id=%u",effect,handle.id);
    return true;
}
} // namespace
bool Spawn(uint32_t effect,bool pool,bool directional,Vec3 ground,Vec3 direction,float scale,bool custom,int footprint,blood::replay::Placement* placed) {
    using namespace blood::replay;
    uint32_t art=pool?kScorch:directional?kStreakFirst+effect%4:kSplatFirst+effect%8;
    if((pool&&custom)||footprint) ScanArt();
    if(pool&&custom&&!availablePools.empty()) {
        const auto* name=availablePools[blood::Mix(effect)%availablePools.size()];
        for(uint32_t i=kPoolFirst;i<=kPoolLast;++i) if(ArtName(i)==name) { art=i;break; }
    }
    const bool useFoot=!pool&&footprint>=1&&footprint<=4&&availableFeet[footprint-1];
    if(useFoot) art=kFootFirst+uint32_t(footprint-1);
    const float yaw=(directional||useFoot)?std::atan2(direction.x,direction.z):static_cast<float>((effect*137u)%360u)*.0174532925f;
    scale=std::clamp(scale,.025f,1.f);
    if(!SpawnArt(effect,art,ground,yaw,scale)) return false;
    if(placed) *placed={art,yaw,scale};
    return true;
}
bool SpawnRecorded(uint32_t effect,uint32_t art,Vec3 ground,float yaw,float scale) {
    const auto* name=ArtName(art);
    if(!name) return false;
    // Missing custom art in somebody else's replay must not disable all other effects.
    if(GetTemplate && Library.Resolved() && *Library && !GetTemplate(*Library,name)) {
        api->Log("EWBS replay missing template: %s",name); return false;
    }
    return SpawnArt(effect,art,ground,yaw,scale);
}
bool HasEffect(uint32_t effect) { return effects.count(effect)!=0; }
bool DeletingEffect(uint32_t effect) { return deleting.count(effect)!=0; }
bool Grow(uint32_t effect,float scale) {
    if(!ready||failed) return false;
    auto it=effects.find(effect); if(it==effects.end()) return false;
    if(!Valid(it->second)) { effects.erase(it); return false; }
    scale=std::clamp(scale,.025f,1.f);
    // Avoid the visible 0.008 quantization in earlier builds. The threshold is only
    // floating-point noise; final animation target is applied exactly.
    if(std::fabs(scale-it->second.size)>.00005f) Place(it->second,scale);
    return true;
}
void StartAnimation(uint32_t effect,int now,float max,float seconds) {
    auto it=effects.find(effect);
    if(it==effects.end() || !it->second.pool) return;
    animations[effect]={now,it->second.size,std::clamp(max,it->second.size,1.f),std::max(.1f,seconds)};
}
void StopAnimation(uint32_t effect) {
    animations.erase(effect); // freeze the mark in world space
}
void Animate(int now) {
    if(!ready||failed||animations.empty()||now==lastAnimation) return;
    lastAnimation=now;
    // Each handle is revalidated against the client's actual live list before writes.
    RefreshLive();
    for(auto it=animations.begin();it!=animations.end();) {
        auto& a=it->second;
        const float age=std::max(0.f,(now-a.start)*.001f);
        const float scale=blood::PoolScale(age,a.seconds,a.maximum,a.initial);
        if(!Grow(it->first,scale) || age>=a.seconds) {
            // Exact final size even if the last frame fell below the noise threshold.
            auto e=effects.find(it->first);
            if(e!=effects.end() && age>=a.seconds && Valid(e->second)) {
                if(e->second.size!=a.maximum) Place(e->second,a.maximum);
                if(it->first<kProbeMin) api->Log("EWBS pool growth complete #%u scale=%.3f",it->first,a.maximum);
            }
            it=animations.erase(it);
        } else ++it;
    }
}
bool RemoveProbe(uint32_t effect) {
    if(!ready||!AutoDelete.Resolved()) return false;
    auto it=effects.find(effect); if(it==effects.end()||!Valid(it->second)) return false;
    if(effect>=kProbeMin) api->Log("EWBS probe delete request #%u autoDelete=0 (engine timer)",effect);
    // Entity_Client::Update expires nonnegative timers, sets EF_DELETE_ME;
    // GameClient::UpdateEntitites observes that flag and invokes the native destructor.
    // Never free memory or unlink live game objects ourselves.
    AutoDelete(it->second.ptr)=0;
    animations.erase(effect);
    deleting.emplace(effect,PendingDelete{it->second,game::TimeMs(),false});
    if(!it->second.basic && DecalsDirty.Resolved()) *DecalsDirty=true;
    effects.erase(it);
    return true;
}
void RemoveAllEffects() {
    RefreshLive();
    std::vector<uint32_t> ids;
    for(const auto& kv:effects) ids.push_back(kv.first);
    for(auto id:ids) RemoveProbe(id);
}

}
