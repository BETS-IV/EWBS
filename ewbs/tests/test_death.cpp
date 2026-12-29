#include "../src/death/Motion.h"
#include <cassert>
#include <iostream>
using namespace ewbs::death;
int main(){
    Pose p{};p.size=sizeof(p);p.count=clip::kJoints+2;p.id=123;p.timeMs=200;p.settled=p.visible=p.clearFloor=1;
    for(int i=0;i<p.count;i++){
        p.parent[i]=i==0?-1:i-1;
        std::snprintf(p.names[i],48,"%s",i>=2?clip::kNames[i-2]:i==0?"Bip001":"Bip001 Pelvis");
        p.world[i][0]=p.world[i][5]=p.world[i][10]=1;
        p.world[i][3]=i*.02f;p.world[i][7]=.15f;
    }
    assert(ValidPose(p));auto e=Capture(p);assert(ValidEvent(e));auto original=p;
    assert(Apply(e,p));for(int i=0;i<p.count;i++)for(int k=0;k<12;k++)assert(std::abs(p.world[i][k]-original.world[i][k])<.0001f);
    p.timeMs=2200;assert(Apply(e,p));bool changed=false;
    for(int i=2;i<p.count;i++)if(std::abs(p.world[i][0]-original.world[i][0])>.001f)changed=true;assert(changed);
    auto animated=p;assert(Apply(e,p));assert(std::memcmp(&p,&animated,sizeof(p))==0);
    p.timeMs=original.timeMs+kDuration+1;assert(Apply(e,p));
    for(int i=0;i<p.count;i++)for(int k=0;k<12;k++)assert(std::abs(p.world[i][k]-original.world[i][k])<.0001f);
    p.timeMs=original.timeMs-1;assert(!Apply(e,p));p.timeMs=2200;p.names[3][0]='Z';assert(!Apply(e,p));
    auto bytes=Encode({e});std::vector<Event> loaded;assert(Decode(bytes.data(),bytes.size(),loaded)&&loaded.size()==1);assert(std::memcmp(&loaded[0],&e,sizeof(e))==0);
    assert(!Decode(bytes.data(),bytes.size()-1,loaded));assert(!Decode(bytes.data(),7,loaded));assert(Decode(nullptr,0,loaded)&&loaded.empty());
    auto dup=Encode({e,e});assert(!Decode(dup.data(),dup.size(),loaded));e.world[1][3]=NAN;auto bad=Encode({e});assert(!Decode(bad.data(),bad.size(),loaded));
    // All four clips: deterministic playback, different motion, exact settled endpoints.
    int choices[kClipCount]{};
    for(unsigned id=1;id<=1000;id++){original.id=id;choices[Choose(original,123)]++;}
    original.id=123;
    for(int c=0;c<kClipCount;c++){
        assert(choices[c]>0);
        auto event=Capture(original,c);bool moved=false;
        for(int t=50;t<Duration(c);t+=50){
            auto a=original,b=original;a.timeMs=b.timeMs=event.start+t;
            assert(Apply(event,a)&&Apply(event,b));assert(std::memcmp(&a,&b,sizeof(a))==0);
            for(int i=0;i<a.count;i++)for(int j=0;j<12;j++)if(std::abs(a.world[i][j]-original.world[i][j])>.002f)moved=true;
        }
        assert(moved);
        auto end=original;end.timeMs=event.start+Duration(c);assert(Apply(event,end));
        assert(std::memcmp(end.world,original.world,sizeof(end.world))==0);
    }
    // Floor and wall constraints preserve the initial clearance. Test the entire timeline.
    original.planeCount=2;original.planes[0]={0,1,0,.14f};original.planes[1]={-1,0,0,-.61f};
    bool limited=false;
    for(int c=0;c<kClipCount;c++){
        auto event=Capture(original,c);
        std::array<M,kMaxNodes> base{},out{};
        for(int i=0;i<original.count;i++)std::memcpy(base[i].a,original.world[i],48);
        for(int t=25;t<Duration(c);t+=50){
            auto a=original;a.timeMs=event.start+t;float factor;
            assert(Apply(event,a,&factor));
            for(int i=0;i<a.count;i++)std::memcpy(out[i].a,a.world[i],48);
            assert(ContactSafe(event,original,base,out));
            for(float cap:PlannedRegions(event,t))if(cap<event.strength-.01f)limited=true;
        }
    }
    assert(limited);
    // A realistic branch hierarchy (separate left and right arms/legs).
    // Independent limb plans must preserve more motion than the old global cap
    // when just one region contacts a surface.
    Pose branched=original;
    auto idx=[&](const char* name){for(int i=0;i<branched.count;i++)if(std::strcmp(branched.names[i],name)==0)return i;return -1;};
    for(int i=2;i<branched.count;i++){
        const char* name=branched.names[i];int parent=1;
        auto side=std::strstr(name,"Bip001 R ")?"R":"L";
        auto limb=[&](const char* part){char n[48];std::snprintf(n,48,"Bip001 %s %s",side,part);return idx(n);};
        if(std::strstr(name,"Spine1"))parent=idx("Bip001 Spine");
        else if(std::strstr(name,"Neck"))parent=idx("Bip001 Spine1");
        else if(std::strstr(name,"Head"))parent=idx("Bip001 Neck");
        else if(std::strstr(name,"Calf"))parent=limb("Thigh");
        else if(std::strstr(name,"Foot"))parent=limb("Calf");
        else if(std::strstr(name,"Toe"))parent=limb("Foot");
        else if(std::strstr(name,"Clavicle"))parent=idx("Bip001 Spine1");
        else if(std::strstr(name,"UpperArm"))parent=limb("Clavicle");
        else if(std::strstr(name,"Forearm"))parent=limb("UpperArm");
        else if(std::strstr(name,"Hand"))parent=limb("Forearm");
        else if(std::strstr(name,"Finger"))parent=limb("Hand");
        assert(parent>=0&&parent<i);branched.parent[i]=parent;
        float x=branched.world[parent][3],z=branched.world[parent][11],y=branched.world[parent][7];
        int g=Group(name);
        if(g==0||g==1)x+=.12f;
        else if(g==2||g==3||g>=6){x+=.04f;z+=(g==2||g==6?-.12f:.12f);}
        else{x-=.16f;z+=(g==4?-.025f:.025f);}
        branched.world[i][3]=x;branched.world[i][7]=y;branched.world[i][11]=z;
    }
    branched.planeCount=2;branched.planes[0]={0,1,0,.14f};branched.planes[1]={0,0,1,.02f}; // one-sided constraint
    assert(ValidPose(branched));
    bool separated=false;double oldMotion=0,newMotion=0;
    for(int c=0;c<kClipCount;c++){
        auto event=Capture(branched,c);assert(event.planCount==kClips[c].frames);
        auto oldEvent=event;oldEvent.legacy=2;PreparePlan(oldEvent,branched);
        std::array<M,kMaxNodes> base{},out{};
        for(int i=0;i<branched.count;i++)std::memcpy(base[i].a,branched.world[i],48);
        float maxMotion=0;
        for(int t=0;t<Duration(c);t+=8){
            auto a=branched,b=branched;a.timeMs=b.timeMs=event.start+t;
            assert(Apply(oldEvent,a)&&Apply(event,b));
            auto strengths=PlannedRegions(event,t);
            auto extrema=std::minmax_element(strengths.begin(),strengths.end());
            if(*extrema.second-*extrema.first>.20f)separated=true;
            for(int i=0;i<b.count;i++){
                std::memcpy(out[i].a,b.world[i],48);
                for(int j:{3,7,11}){
                    float v=std::abs(b.world[i][j]-branched.world[i][j]);
                    oldMotion+=std::abs(a.world[i][j]-branched.world[i][j]);newMotion+=v;maxMotion=std::max(maxMotion,v);
                }
            }
            assert(ContactSafe(event,branched,base,out));
            auto seek=branched;seek.timeMs=b.timeMs;assert(Apply(event,seek)&&std::memcmp(&b,&seek,sizeof(b))==0);
        }
        assert(maxMotion>.002f);
    }
    std::cout<<"regional vs whole-body absolute translation sum "<<newMotion<<" / "<<oldMotion<<"\n";
    assert(separated&&newMotion>oldMotion);
    auto version2=Capture(original,2);auto encoded=Encode({version2});
    assert(Decode(encoded.data(),encoded.size(),loaded)&&loaded[0].clipId==2&&loaded[0].planeCount==2&&loaded[0].planCount==version2.planCount);
    auto restored=original;restored.timeMs=version2.start+500;auto live=restored;assert(Apply(version2,live)&&Apply(loaded[0],restored)&&std::memcmp(&live,&restored,sizeof(live))==0);
    auto invalidPlan=version2;invalidPlan.plan[5]=NAN;auto invalidEncoded=Encode({invalidPlan});assert(!Decode(invalidEncoded.data(),invalidEncoded.size(),loaded));
    invalidPlan=version2;invalidPlan.planCount=kPlanFrames+1;invalidEncoded=Encode({invalidPlan});assert(!Decode(invalidEncoded.data(),invalidEncoded.size(),loaded));
    std::vector<uint8_t> oldV2;uint32_t v2magic=kMagicV2,one=1;auto v2event=version2;v2event.legacy=0;Append(oldV2,&v2magic,4);Append(oldV2,&one,4);Append(oldV2,&v2event,kV2Size);assert(Decode(oldV2.data(),oldV2.size(),loaded)&&loaded[0].legacy==0&&loaded[0].planCount==0);
    auto v3event=version2;v3event.legacy=2;PreparePlan(v3event,original);
    std::vector<uint8_t> oldV3;uint32_t v3magic=kMagicV3;Append(oldV3,&v3magic,4);Append(oldV3,&one,4);Append(oldV3,&v3event,kV3Size);
    assert(Decode(oldV3.data(),oldV3.size(),loaded)&&loaded[0].legacy==2);
    auto next=Capture(original,3);next.start=version2.start+Duration(version2.clipId)+100;
    auto pair=Encode({version2,next});assert(Decode(pair.data(),pair.size(),loaded)&&loaded.size()==2);
    assert(!FindAt(loaded,original.id,version2.start-1));
    assert(FindAt(loaded,original.id,next.start-1)->clipId==version2.clipId);
    assert(FindAt(loaded,original.id,next.start)->clipId==next.clipId);
    assert(Finished(loaded[0],next.start));
    next.start=version2.start+1;pair=Encode({version2,next});assert(!Decode(pair.data(),pair.size(),loaded));
    auto invalidRegion=version2;invalidRegion.regionPlan[0][0]=NAN;pair=Encode({invalidRegion});assert(!Decode(pair.data(),pair.size(),loaded));
    auto invalid=version2;invalid.clipId=99;encoded=Encode({invalid});assert(!Decode(encoded.data(),encoded.size(),loaded));
    invalid=version2;invalid.planes[0].y=NAN;encoded=Encode({invalid});assert(!Decode(encoded.data(),encoded.size(),loaded));
    invalid=version2;invalid.planeCount=kMaxPlanes+1;encoded=Encode({invalid});assert(!Decode(encoded.data(),encoded.size(),loaded));
    // Historical v1 payload: exact legacy size and original GroundPain settings.
    std::vector<uint8_t> old;uint32_t magic=kMagicV1,count=1;Append(old,&magic,4);Append(old,&count,4);
    Append(old,&version2,kV1Size);assert(Decode(old.data(),old.size(),loaded));
    assert(loaded[0].legacy==1&&loaded[0].clipId==0&&loaded[0].planeCount==0&&loaded[0].strength==1);
    int total=0;for(unsigned i=1;i<=10000;i++){assert(!Roll(777,i,0));assert(Roll(777,i,100));total+=Roll(777,i,25);}
    assert(total>2300&&total<2700);assert(8+sizeof(Event)*kEventLimit<1u<<20);
    std::cout<<"death playback, replay, validation and chance PASS ("<<total<<"/10000)\n";
}
