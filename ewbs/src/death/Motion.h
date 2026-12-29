#pragma once
#include "Bridge.h"
#include "groundpain.generated.h"
#include "neckknee.generated.h"
#include "flail.generated.h"
#include "roll.generated.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstddef>
#include <vector>
namespace ewbs::death {
namespace clip=groundpain;
struct Clip {const char* name;int frames;const float (*delta)[clip::kJoints][4];const float (*ref)[4];float weight;};
inline constexpr Clip kClips[]={
 {"GroundPain",groundpain::kFrames,groundpain::kDelta,groundpain::kReference,.75f},
 {"NeckKnee",neckknee::kFrames,neckknee::kDelta,neckknee::kReference,.70f},
 {"Flail",flail::kFrames,flail::kDelta,flail::kReference,.52f},
 {"Roll",roll::kFrames,roll::kDelta,roll::kReference,.58f}};
inline constexpr int kClipCount=4;
struct M { float a[12]{}; };
inline M Mul(const M& l,const M& r) {
    M out;
    for(int i=0;i<3;i++)for(int j=0;j<4;j++){
        for(int k=0;k<3;k++)out.a[4*i+j]+=l.a[4*i+k]*r.a[4*k+j];
        if(j==3)out.a[4*i+j]+=l.a[4*i+3];
    }
    return out;
}
inline bool Inv(const M& m,M& o) {
    const float* a=m.a;auto* b=o.a;
    b[0]=a[5]*a[10]-a[6]*a[9]; b[1]=a[2]*a[9]-a[1]*a[10]; b[2]=a[1]*a[6]-a[2]*a[5];
    b[4]=a[6]*a[8]-a[4]*a[10]; b[5]=a[0]*a[10]-a[2]*a[8]; b[6]=a[2]*a[4]-a[0]*a[6];
    b[8]=a[4]*a[9]-a[5]*a[8]; b[9]=a[1]*a[8]-a[0]*a[9]; b[10]=a[0]*a[5]-a[1]*a[4];
    float d=a[0]*b[0]+a[1]*b[4]+a[2]*b[8];
    if(!std::isfinite(d)||std::abs(d)<1e-6f)return false;
    for(int i=0;i<3;i++){for(int j=0;j<3;j++)b[4*i+j]/=d;b[4*i+3]=-(b[4*i]*a[3]+b[4*i+1]*a[7]+b[4*i+2]*a[11]);}
    return true;
}
struct Q{float w,x,y,z;};
inline Q Normal(Q q) {
    float len=std::sqrt(q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z);
    if(!std::isfinite(len)||len<1e-6f)return {1,0,0,0};
    return {q.w/len,q.x/len,q.y/len,q.z/len};
}
inline Q Nlerp(Q a,Q b,float t) {
    if(a.w*b.w+a.x*b.x+a.y*b.y+a.z*b.z<0)b={-b.w,-b.x,-b.y,-b.z};
    return Normal({a.w+(b.w-a.w)*t,a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t});
}
inline M Rot(Q q) {
    float w=q.w,x=q.x,y=q.y,z=q.z;
    return {{1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),0,2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),0,2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y),0}};
}
inline float Smooth(float f){f=std::clamp(f,0.f,1.f);return f*f*(3-2*f);}
inline constexpr int kDuration=(clip::kFrames-1)*1000/clip::kFps;
inline int Duration(int id){return (kClips[id].frames-1)*1000/clip::kFps;}
inline Q RawSample(int id,int j,float frame) {
    const auto& c=kClips[id];
    frame=std::clamp(frame,0.f,float(c.frames-1));
    int a=int(frame),b=std::min(a+1,c.frames-1);
    auto q=[&](int i){auto* p=c.delta[i][j];return Q{p[0],p[1],p[2],p[3]};};
    return Nlerp(q(a),q(b),frame-a);
}
struct Key {Q rotation{1,0,0,0};float weight=0;};
inline Key MotionKey(int id,int j,int elapsed,uint32_t mode) {
    const auto& c=kClips[id];int duration=Duration(id);
    float frame=elapsed*clip::kFps/1000.f;
    Q r=RawSample(id,j,frame);
    if(mode>=2){
        // Symmetric short quaternion filter, no phase lag or frame-rate dependency.
        Q sum{0,0,0,0};const float weights[]={1,2,3,2,1};
        for(int k=-2;k<=2;k++){
            Q q=RawSample(id,j,frame+k);
            if(q.w*r.w+q.x*r.x+q.y*r.y+q.z*r.z<0)q={-q.w,-q.x,-q.y,-q.z};
            float w=weights[k+2];sum.w+=w*q.w;sum.x+=w*q.x;sum.y+=w*q.y;sum.z+=w*q.z;
        }
        r=Normal(sum);
    }
    if(r.w<0)r={-r.w,-r.x,-r.y,-r.z};
    float angle=2*std::acos(std::clamp(r.w,0.f,1.f));
    float limit=angle>1.05f?1.05f/angle:1.f;
    float fadeIn=mode==1?300.f:std::min(300.f,duration*.23f);
    float fadeOut=mode==1?500.f:std::min(500.f,duration*.28f);
    return {r,c.weight*limit*Smooth(elapsed/fadeIn)*Smooth((duration-elapsed)/fadeOut)};
}
inline Q Sample(int id,int j,int elapsed,float strength=1.f,bool legacy=false){
    auto key=MotionKey(id,j,elapsed,legacy?1u:0u);
    return Nlerp({1,0,0,0},key.rotation,key.weight*strength);
}
inline uint32_t Hash(const Pose& p) {
    uint32_t h=2166136261u;
    for(int i=0;i<p.count;i++){
        for(int j=0;j<48&&p.names[i][j];j++){h^=uint8_t(p.names[i][j]);h*=16777619u;}
        h^=uint32_t(p.parent[i]+1);h*=16777619u;
    }
    return h;
}
inline int Joint(const char* name){for(int j=0;j<clip::kJoints;j++)if(std::strncmp(name,clip::kNames[j],48)==0)return j;return -1;}
inline bool ValidMatrix(const float* m) {
    for(int i=0;i<12;i++)if(!std::isfinite(m[i])||std::abs(m[i])>(i%4==3?100000.f:10.f))return false;
    M a,b;std::memcpy(a.a,m,48);return Inv(a,b);
}
inline bool ValidPose(const Pose& p) {
    if(p.size!=sizeof(Pose)||p.count<20||p.count>kMaxNodes||p.timeMs<0||p.timeMs>86400000||!p.id)return false;
    int joints=0;
    for(int i=0;i<p.count;i++){
        if(p.parent[i]<-1||p.parent[i]>=i||!std::memchr(p.names[i],0,48)||!ValidMatrix(p.world[i]))return false;
        if(Joint(p.names[i])>=0)++joints;
    }
    return joints>=20;
}
inline bool ValidPlane(const Plane& pl){
    float n=pl.x*pl.x+pl.y*pl.y+pl.z*pl.z;
    return std::isfinite(n)&&n>.95f&&n<1.05f&&std::isfinite(pl.d)&&std::abs(pl.d)<200000.f;
}
inline constexpr int kPlanFrames=groundpain::kFrames;
inline constexpr int kGroups=8;
inline constexpr const char* kGroupNames[kGroups]={"torso","head","leftArm","rightArm","leftLeg","rightLeg","leftFingers","rightFingers"};
using Strengths=std::array<float,kGroups>;
inline int Group(const char* name){
    if(std::strstr(name,"Neck")||std::strstr(name,"Head"))return 1;
    int side=std::strstr(name,"Bip001 R ")?1:0;
    if(std::strstr(name,"Finger"))return 6+side;
    if(std::strstr(name,"Clavicle")||std::strstr(name,"UpperArm")||std::strstr(name,"Forearm")||std::strstr(name,"Hand"))return 2+side;
    if(std::strstr(name,"Thigh")||std::strstr(name,"Calf")||std::strstr(name,"Foot")||std::strstr(name,"Toe"))return 4+side;
    return 0;
}
static_assert(neckknee::kFrames<=kPlanFrames&&flail::kFrames<=kPlanFrames&&roll::kFrames<=kPlanFrames);
struct Event {
    uint32_t id=0,hash=0;
    int32_t start=0,count=0;
    float world[kMaxNodes][12]{};
    int32_t clipId=0,planeCount=0;
    float strength=1.f;
    uint32_t legacy=0; // motion mode: 0=v2, 1=v1, 2=smoothed v3, 3=regional v4
    Plane planes[kMaxPlanes]{};
    int32_t planCount=0;
    float plan[kPlanFrames]{};
    float regionPlan[kGroups-1][kPlanFrames]{};
};
inline float Match(const Pose& p,int id){
    float total=0;int n=0;
    for(int i=0;i<p.count;i++){
        int j=Joint(p.names[i]),parent=p.parent[i];
        if(j<0||parent<0||std::strstr(p.names[i],"Finger")||std::strstr(p.names[i],"Toe"))continue;
        M m,par,inv;std::memcpy(m.a,p.world[i],48);std::memcpy(par.a,p.world[parent],48);
        if(!Inv(par,inv))continue;
        auto local=Mul(inv,m);auto* q=kClips[id].ref[j];
        auto ref=Rot(Normal({q[0],q[1],q[2],q[3]}));float trace=0;
        for(int r=0;r<3;r++)for(int c=0;c<3;c++)trace+=local.a[r*4+c]*ref.a[r*4+c];
        total+=std::clamp((trace+1.f)*.25f,0.f,1.f);++n;
    }
    return n?total/n:.5f;
}
inline uint32_t Mix(uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return x;}
inline int Choose(const Pose& p,uint32_t seed){
    // Pose-match weights favor similar poses while preserving variety for additive clips.
    float w[kClipCount],sum=0;
    for(int i=0;i<kClipCount;i++){float m=Match(p,i);sum+=(w[i]=.20f+m*m);}
    float r=(Mix(seed^p.id*0x9e3779b9u^0x98fd10u)%10000)/10000.f*sum;
    for(int i=0;i<kClipCount-1;i++)if((r-=w[i])<0)return i;
    return kClipCount-1;
}
inline void PreparePlan(Event& e,const Pose& p);
inline Event Capture(const Pose& p,int id=0){
    Event e;e.id=p.id;e.hash=Hash(p);e.start=p.timeMs;e.count=p.count;e.clipId=id;e.legacy=3;
    e.strength=.65f+.35f*Match(p,id);
    std::memcpy(e.world,p.world,sizeof(e.world));
    for(int i=0;i<std::clamp(p.planeCount,0,kMaxPlanes);i++)
        if(ValidPlane(p.planes[i]))e.planes[e.planeCount++]=p.planes[i];
    if(e.planeCount)PreparePlan(e,p);
    return e;
}
inline bool ValidEvent(const Event& e) {
    if(!e.id||e.count<20||e.count>kMaxNodes||e.start<0||e.start>86400000||
       e.clipId<0||e.clipId>=kClipCount||e.planeCount<0||e.planeCount>kMaxPlanes||
       !std::isfinite(e.strength)||e.strength<0||e.strength>1||e.legacy>3||
       (e.legacy==1&&(e.clipId!=0||e.planeCount!=0||e.strength!=1)))return false;
    for(int i=0;i<e.count;i++)if(!ValidMatrix(e.world[i]))return false;
    for(int i=0;i<e.planeCount;i++)if(!ValidPlane(e.planes[i]))return false;
    int expected=(e.legacy>=2&&e.planeCount)?kClips[e.clipId].frames:0;
    if(e.planCount!=expected)return false;
    for(int i=0;i<e.planCount;i++)if(!std::isfinite(e.plan[i])||e.plan[i]<0||e.plan[i]>e.strength+.00001f)return false;
    if(e.legacy==3)for(int g=0;g<kGroups-1;g++)for(int i=0;i<e.planCount;i++)if(!std::isfinite(e.regionPlan[g][i])||e.regionPlan[g][i]<0||e.regionPlan[g][i]>e.strength+.00001f)return false;
    return true;
}
inline float Distance(const Plane& p,const M& m){return p.x*m.a[3]+p.y*m.a[7]+p.z*m.a[11]-p.d;}
inline float Radius(const char* name){
    if(std::strstr(name,"Head")||std::strstr(name,"Pelvis")||std::strstr(name,"Spine"))return .09f;
    if(std::strstr(name,"Thigh")||std::strstr(name,"Calf")||std::strstr(name,"UpperArm"))return .06f;
    return .035f;
}
inline bool ContactSafe(const Event& e,const Pose& p,const std::array<M,kMaxNodes>& base,const std::array<M,kMaxNodes>& out){
    for(int k=0;k<e.planeCount;k++){
        const auto& pl=e.planes[k];
        for(int i=0;i<p.count;i++){
            if(Joint(p.names[i])<0&&!std::strstr(p.names[i],"Pelvis"))continue;
            float b=Distance(pl,base[i]),v=Distance(pl,out[i]),r=Radius(p.names[i]);
            // Higher/side surfaces apply locally; do not treat furniture as an infinite raised floor.
            if(k>0&&(b<-.04f||b>.45f))continue;
            if(v<std::min(b,r)-.008f)return false;
            int parent=p.parent[i];
            if(parent>=0){
                float bp=(b+Distance(pl,base[parent]))*.5f;
                float vp=(v+Distance(pl,out[parent]))*.5f;
                if((k==0||(bp>=-.04f&&bp<=.45f))&&vp<std::min(bp,r)-.008f)return false;
            }
        }
    }
    return true;
}
// Precompute the skeleton and active contact tests once. No world or engine calls.
struct ContactCheck {int plane,i,parent;float minimum;};
struct Evaluator {
    const Event& e;const Pose& p;
    std::array<M,kMaxNodes> base{},local{},out{};
    std::array<int,kMaxNodes> joints{},groups{};
    std::array<Key,kMaxNodes> keys{};
    std::vector<ContactCheck> checks;
    bool valid=true;
    Evaluator(const Event& event,const Pose& pose):e(event),p(pose){
        for(int i=0;i<p.count;i++)std::memcpy(base[i].a,e.world[i],48);
        for(int i=0;i<p.count;i++){
            int parent=p.parent[i];local[i]=base[i];joints[i]=Joint(p.names[i]);groups[i]=Group(p.names[i]);
            if(parent>=0){M inv;if(!Inv(base[parent],inv)){valid=false;return;}local[i]=Mul(inv,base[i]);}
        }
        for(int k=0;k<e.planeCount;k++)for(int i=0;i<p.count;i++){
            if(joints[i]<0&&!std::strstr(p.names[i],"Pelvis"))continue;
            const auto& pl=e.planes[k];float b=Distance(pl,base[i]),r=Radius(p.names[i]);
            if(k>0&&(b<-.04f||b>.45f))continue;
            checks.push_back({k,i,-1,std::min(b,r)});
            int parent=p.parent[i];
            if(parent>=0){
                float bp=(b+Distance(pl,base[parent]))*.5f;
                if(k==0||(bp>=-.04f&&bp<=.45f))checks.push_back({k,i,parent,std::min(bp,r)});
            }
        }
    }
    void SetTime(int elapsed){
        for(int i=0;i<p.count;i++)keys[i]=joints[i]>=0&&elapsed<Duration(e.clipId)?MotionKey(e.clipId,joints[i],elapsed,e.legacy):Key{};
    }
    void Build(const Strengths& strength){
        for(int i=0;i<p.count;i++){
            M m=local[i];int parent=p.parent[i];
            if(joints[i]>=0&&keys[i].weight>0&&strength[groups[i]]>0)m=Mul(m,Rot(Nlerp({1,0,0,0},keys[i].rotation,keys[i].weight*strength[groups[i]])));
            out[i]=parent>=0?Mul(out[parent],m):m;
        }
    }
    void Build(float strength){Strengths all;all.fill(strength);Build(all);}
    bool Safe(float tolerance=.008f) const {
        for(const auto& c:checks){
            float v=Distance(e.planes[c.plane],out[c.i]);
            if(c.parent>=0)v=(v+Distance(e.planes[c.plane],out[c.parent]))*.5f;
            if(v<c.minimum-tolerance)return false;
        }
        return true;
    }
    float Limit(float factor,float tolerance=.008f){
        Build(factor);
        if(Safe(tolerance))return factor;
        float lo=0,hi=factor;
        for(int i=0;i<8;i++){float mid=(lo+hi)*.5f;Build(mid);if(Safe(tolerance))lo=mid;else hi=mid;}
        Build(lo);if(!Safe(tolerance)){out=base;return 0;}return lo;
    }
    // Limit just one region while keeping earlier (parent-side) regions fixed.
    float LimitRegion(Strengths& strengths,int g,float target,float tolerance=.006f){
        strengths[g]=target;Build(strengths);
        if(Safe(tolerance))return target;
        float lo=0,hi=target;
        for(int i=0;i<7;i++){float mid=(lo+hi)*.5f;strengths[g]=mid;Build(strengths);if(Safe(tolerance))lo=mid;else hi=mid;}
        strengths[g]=lo;Build(strengths);
        if(!Safe(tolerance)){strengths[g]=0;return 0;}
        return lo;
    }
    float LimitRegions(Strengths strengths){
        Build(strengths);
        if(Safe())return *std::max_element(strengths.begin(),strengths.end());
        // Normally the smoothed regional plan passes. Last-resort uniform reduction
        // retains the safety guarantee if interpolation crosses a collision boundary.
        Strengths adjusted{};float lo=0,hi=1;
        for(int i=0;i<8;i++){
            float mid=(lo+hi)*.5f;
            for(int g=0;g<kGroups;g++)adjusted[g]=strengths[g]*mid;
            Build(adjusted);if(Safe())lo=mid;else hi=mid;
        }
        for(int g=0;g<kGroups;g++)adjusted[g]=strengths[g]*lo;
        Build(adjusted);if(!Safe()){out=base;return 0;}
        return *std::max_element(adjusted.begin(),adjusted.end());
    }
};
inline const float* RegionCurve(const Event& e,int g){return g==0||e.legacy!=3?e.plan:e.regionPlan[g-1];}
inline float* RegionCurve(Event& e,int g){return g==0?e.plan:e.regionPlan[g-1];}
inline void SmoothCaps(const std::array<float,kPlanFrames>& caps,float* plan,int n,float strength,int radius,int blur){
    std::array<float,kPlanFrames> eroded{};
    for(int i=0;i<n;i++){
        eroded[i]=strength;
        for(int j=std::max(0,i-radius);j<=std::min(n-1,i+radius);j++)eroded[i]=std::min(eroded[i],caps[j]);
    }
    for(int i=0;i<n;i++){
        float sum=0,wSum=0;
        for(int j=-blur;j<=blur;j++){float w=float(blur+1-std::abs(j));sum+=w*eroded[std::clamp(i+j,0,n-1)];wSum+=w;}
        plan[i]=std::clamp(sum/wSum,0.f,strength);
    }
}
inline void PreparePlan(Event& e,const Pose& p){
    Evaluator eval(e,p);if(!eval.valid)return;
    int n=kClips[e.clipId].frames;e.planCount=n;
    std::array<float,kPlanFrames> caps{};
    if(e.legacy!=3){
        for(int i=0;i<n;i++){
            eval.SetTime(std::min(Duration(e.clipId),(i*1000+15)/30));caps[i]=eval.Limit(e.strength,.003f);
        }
        int radius=std::min(6,std::max(2,n/8));int blur=std::min(4,std::max(1,radius-2));
        SmoothCaps(caps,e.plan,n,e.strength,radius,blur);return;
    }
    // Order: torso -> head, arms, legs -> fingers. A contacting limb no
    // longer reduces a different limb's motion; earlier curves are fixed
    // before later ones are tested, not solved independently in isolation.
    const int radius=std::min(4,std::max(2,n/10)),blur=std::min(2,radius-1);
    std::vector<std::array<Key,kMaxNodes>> sampled(n);
    for(int i=0;i<n;i++){eval.SetTime(std::min(Duration(e.clipId),(i*1000+15)/30));sampled[i]=eval.keys;}
    for(int g=0;g<kGroups;g++){
        for(int i=0;i<n;i++){
            eval.keys=sampled[i];
            Strengths strengths{};
            for(int h=0;h<g;h++)strengths[h]=RegionCurve(e,h)[i];
            caps[i]=eval.LimitRegion(strengths,g,e.strength);
        }
        SmoothCaps(caps,RegionCurve(e,g),n,e.strength,radius,blur);
    }
}
inline Strengths PlannedRegions(const Event& e,int elapsed){
    Strengths strengths{};if(!e.planCount){strengths.fill(e.strength);return strengths;}
    float f=std::clamp(elapsed*clip::kFps/1000.f,0.f,float(e.planCount-1));
    int a=int(f),b=std::min(a+1,e.planCount-1);
    for(int g=0;g<kGroups;g++){
        auto curve=RegionCurve(e,g);strengths[g]=curve[a]+(curve[b]-curve[a])*(f-a);
    }
    return strengths;
}
inline float PlannedStrength(const Event& e,int elapsed){
    auto strengths=PlannedRegions(e,elapsed);return *std::max_element(strengths.begin(),strengths.end());
}
inline bool Apply(const Event& e,Pose& p,float* usedStrength=nullptr) {
    if(e.id!=p.id||e.hash!=Hash(p)||e.count!=p.count||p.timeMs<e.start||!ValidPose(p)||!ValidEvent(e))return false;
    const int elapsed=p.timeMs-e.start;
    if(elapsed>=Duration(e.clipId)){
        std::memcpy(p.world,e.world,sizeof(e.world));
        if(usedStrength)*usedStrength=e.strength;
        return true;
    }
    Evaluator eval(e,p);if(!eval.valid)return false;
    eval.SetTime(elapsed);
    float factor=e.legacy==3?eval.LimitRegions(PlannedRegions(e,elapsed)):eval.Limit(PlannedStrength(e,elapsed));
    if(usedStrength)*usedStrength=factor;
    for(int i=0;i<p.count;i++)if(!ValidMatrix(eval.out[i].a))return false;
    for(int i=0;i<p.count;i++)std::memcpy(p.world[i],eval.out[i].a,48);
    return true;
}
inline const Event* FindAt(const std::vector<Event>& events,uint32_t id,int32_t now){
    // Events append in chronological order; choose latest event at or before playback time.
    for(auto it=events.rbegin();it!=events.rend();++it)if(it->id==id&&it->start<=now)return &*it;
    return nullptr;
}
inline bool Finished(const Event& e,int now){return now>=e.start+Duration(e.clipId);}
inline bool Roll(uint32_t seed,uint32_t id,int chance) {
    uint32_t x=seed^id*0x9e3779b9u;x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
    return chance>=100||(chance>0&&x%100u<unsigned(chance));
}
inline constexpr uint32_t kMagic=0x34445045; // EPD4
inline constexpr uint32_t kMagicV3=0x33445045;
inline constexpr uint32_t kMagicV2=0x32445045;
inline constexpr uint32_t kMagicV1=0x31445045;
inline constexpr size_t kV1Size=16+64*48;
inline constexpr size_t kV2Size=kV1Size+16+16*kMaxPlanes;
inline constexpr size_t kV3Size=kV2Size+4+4*kPlanFrames;
inline constexpr size_t kEventLimit=64;
inline void Append(std::vector<uint8_t>& v,const void* data,size_t n){const auto* b=static_cast<const uint8_t*>(data);v.insert(v.end(),b,b+n);}
inline std::vector<uint8_t> Encode(const std::vector<Event>& events){
    std::vector<uint8_t> out;uint32_t count=uint32_t(std::min(events.size(),kEventLimit));
    Append(out,&kMagic,4);Append(out,&count,4);
    for(size_t i=0;i<count;i++)Append(out,&events[i],sizeof(Event));
    return out;
}
inline bool Decode(const void* data,size_t size,std::vector<Event>& out){
    out.clear();if(!data&&!size)return true;if(!data||size<8)return false;
    auto* b=static_cast<const uint8_t*>(data);uint32_t magic,count;
    std::memcpy(&magic,b,4);std::memcpy(&count,b+4,4);
    if((magic!=kMagic&&magic!=kMagicV1&&magic!=kMagicV2&&magic!=kMagicV3)||count>kEventLimit)return false;
    size_t stride=magic==kMagic?sizeof(Event):magic==kMagicV3?kV3Size:magic==kMagicV2?kV2Size:kV1Size;
    if(size!=8+count*stride)return false;
    std::vector<Event> tmp(count);
    for(size_t i=0;i<count;i++){
        std::memcpy(&tmp[i],b+8+i*stride,stride);
        if(magic==kMagicV1){tmp[i].legacy=1;tmp[i].strength=1;}
        if(magic==kMagicV2&&tmp[i].legacy>1)return false;
        if(magic==kMagicV3&&tmp[i].legacy>2)return false;
    }
    for(size_t i=0;i<tmp.size();i++){
        if(!ValidEvent(tmp[i]))return false;
        for(size_t j=0;j<i;j++)if(tmp[i].id==tmp[j].id){
            if(magic!=kMagic||tmp[i].hash!=tmp[j].hash||tmp[i].count!=tmp[j].count||
                tmp[i].start<tmp[j].start+Duration(tmp[j].clipId))return false;
        }
    }
    out.swap(tmp);return true;
}
static_assert(offsetof(Event,clipId)==kV1Size);
static_assert(offsetof(Event,planCount)==kV2Size);
static_assert(offsetof(Event,regionPlan)==kV3Size);
static_assert(sizeof(Event)==kV3Size+4*(kGroups-1)*kPlanFrames);
}
