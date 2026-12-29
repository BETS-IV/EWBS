#include "../src/blood/Model.h"
#include <cassert>
#include <iostream>
using namespace ewbs;
using namespace ewbs::blood;
Snapshot Human(Injury injury=Injury::Light) {
    Snapshot h{}; h.id=10; h.identity=100; h.visible=h.pose=true; h.injury=injury; h.center={0,1,0};
    h.anchor.fill(h.center); h.anchorValid.fill(true); return h;
}
int main() {
    Settings s; s.footprints=false;
    assert(Classify({true,.149f,true})==Region::Torso);
    assert(Classify({true,.15f,true})==Region::LeftArm);
    assert(Classify({true,-.15f,false})==Region::RightArm);
    assert(Classify({false,2.f,false})==Region::Torso);
    assert(PoolScale(0,7,.4f)<PoolScale(3,7,.4f));
    assert(PoolScale(3,7,.4f)<PoolScale(10,7,.4f));
    assert(PoolScale(100,7,.4f)==.4f);
    assert(PoolScale(7,7,.4f)==.4f);
    float previous=PoolScale(0,7,.4f);
    for(int i=1;i<=420;++i) {
        const float next=PoolScale(i/60.f,7,.4f);
        assert(next>=previous && next-previous<.002f); // no 100ms steps or jumps
        previous=next;
    }
    Model m; auto h=Human(Injury::Unhurt);
    m.Tick({h},.1f,s);
    m.AddHit({10,100,Region::Torso,true,0,false},s);
    m.AddHit({10,100,Region::Torso,true,30,true},s);
    assert(m.Records().at(10).wounds.empty());
    h.injury=Injury::Light;
    m.AddHit({10,100,Region::LeftArm,true,30,false},s);
    m.AddHit({10,100,Region::LeftArm,true,30,false},s);
    assert(m.Records().at(10).wounds.size()==1);
    assert(m.Records().at(10).wounds[0].severity>.5f);
    // A moving wounded human eventually leaves a bounded trail.
    int drops=0;
    for(int i=0;i<50;++i) {
        h.center.x+=.1f; h.anchor.fill(h.center);
        for(const auto& c:m.Tick({h},.1f,s)) if(c.kind==Command::Drop) ++drops;
    }
    assert(drops>0 && drops<=s.maxDrops);
    h.injury=Injury::Dead;
    int starts=0; uint32_t pool=0; float max=0;
    for(int i=0;i<100;++i) {
        for(const auto& c:m.Tick({h},.1f,s)) {
            if(c.kind==Command::PoolStart) {++starts;pool=c.effect; max=c.targetScale;assert(c.scale<max&&c.growthSeconds==s.growthSeconds);}
        }
    }
    assert(starts==1 && max>.2f);
    // Moving a settled corpse creates a new pool at the new position, not moving the old effect.
    h.center.x+=1; h.anchor.fill(h.center); int stops=0;
    for(int i=0;i<20;++i) for(const auto& c:m.Tick({h},.1f,s)) {
        if(c.kind==Command::PoolStart) {++starts; assert(c.effect!=pool);}
        if(c.kind==Command::PoolStop) {++stops; assert(c.effect==pool);}
    }
    assert(starts==2 && stops==1);
    // A corpse that keeps moving should not paint a new pool every frame.
    m.Reset();h=Human();m.Tick({h},.1f,s);
    m.AddHit({10,100,Region::Torso,true,100,false},s);h.injury=Injury::Dead;
    for(int i=0;i<60;++i) {
        h.center.x+=.08f;h.anchor.fill(h.center);
        for(const auto& c:m.Tick({h},.1f,s)) assert(c.kind!=Command::PoolStart);
    }
    // The stationary pose produces one pool and no more trail drops.
    starts=0;
    for(int i=0;i<30;++i) for(const auto& c:m.Tick({h},.1f,s)) {
        if(c.kind==Command::PoolStart) ++starts;
        assert(c.kind!=Command::Drop);
    }
    assert(starts==1);
    // Trail spacing is independent of frame cadence (under per-tick work cap).
    auto walk=[&](float dt,int count) {
        Model x; auto human=Human(Injury::Heavy); x.Tick({human},dt,s);
        x.AddHit({10,100,Region::Torso,true,100,false},s);
        x.Tick({human},dt,s);
        std::vector<float> positions;
        for(int i=0;i<count;++i) {
            human.center.x+=dt;human.anchor.fill(human.center);
            for(const auto& c:x.Tick({human},dt,s)) if(c.kind==Command::Drop) positions.push_back(c.position.x);
        }
        return positions;
    };
    auto fast=walk(.05f,120),slow=walk(.1f,60);
    assert(fast.size()>=5 && abs(int(fast.size())-int(slow.size()))<=1);
    for(size_t i=0;i<std::min(fast.size(),slow.size());++i) assert(std::abs(fast[i]-slow[i])<.04f);
    // Fog-hidden and preplaced corpses do not create pools.
    m.Reset();h=Human(Injury::Dead);
    for(int i=0;i<100;++i) assert(m.Tick({h},.1f,s).empty());
    h=Human();m.Tick({h},.1f,s);h.injury=Injury::Dead;h.visible=false;
    for(int i=0;i<100;++i) assert(m.Tick({h},.1f,s).empty());
    // No advancement while paused.
    h.visible=true; assert(m.Tick({h},0,s).empty());
    // Removal or ID reuse discards wounds.
    m.AddHit({10,100,Region::Torso,false,50,false},s);
    h.identity=200; h.injury=Injury::Unhurt; m.Tick({h},.1f,s); assert(m.Records().at(10).wounds.empty());
    m.Tick({},.1f,s); assert(m.Records().empty());
    // failed floor test retries only once.
    m.Reset();h=Human();m.Tick({h},.1f,s);h.injury=Injury::Dead;starts=0;
    for(int i=0;i<100;++i) for(const auto& c:m.Tick({h},.1f,s))
        if(c.kind==Command::PoolStart) {++starts;m.RejectPool(c.human,c.effect);}
    assert(starts==2);
    // cap obeyed even when a corpse moves.
    m.Reset();s.maxPools=1;h=Human();m.Tick({h},.1f,s);h.injury=Injury::Dead;
    for(int i=0;i<30;++i)m.Tick({h},.1f,s);
    h.center.x+=2;
    for(int i=0;i<30;++i)m.Tick({h},.1f,s);
    assert(m.Pools()==1);
    // Pool spawn chance: exact endpoints, intermediate distribution, and no reroll
    // on later frames, repositioning, fog/unknown state, or a failed floor test.
    auto poolCount=[](int chance) {
        Settings cfg; cfg.poolChance=chance; cfg.maxPools=2000; cfg.trails=false;
        Model model; model.Reset(432123u);
        std::vector<Snapshot> humans;
        for(uint32_t i=1;i<=1000;++i) {
            auto unit=Human(Injury::Unhurt); unit.id=i; unit.identity=1000+i;
            humans.push_back(unit);
        }
        model.Tick(humans,.1f,cfg);
        for(auto& unit:humans) unit.injury=unit.id%2?Injury::Dead:Injury::Incap;
        for(int i=0;i<50;++i) model.Tick(humans,.1f,cfg);
        return model.Pools();
    };
    assert(Settings{}.poolChance==100);
    assert(poolCount(0)==0 && poolCount(100)==1000);
    const int half=poolCount(50);
    assert(half>450 && half<550);
    Settings chanceCfg; chanceCfg.poolChance=0; chanceCfg.trails=false;
    Model probability; auto unit=Human(Injury::Unhurt);
    probability.Tick({unit},.1f,chanceCfg);unit.injury=Injury::Incap;
    for(int i=0;i<30;++i) probability.Tick({unit},.1f,chanceCfg);
    assert(probability.Pools()==0 && probability.Records().at(unit.id).poolDecision==PoolDecision::Denied);
    // Changing the slider cannot resurrect a denied roll during the same downed episode.
    chanceCfg.poolChance=100;unit.center.x+=2;unit.visible=false;unit.injury=Injury::Unknown;
    probability.Tick({unit},.1f,chanceCfg);unit.visible=true;unit.injury=Injury::Dead;
    for(int i=0;i<50;++i) probability.Tick({unit},.1f,chanceCfg);
    assert(probability.Pools()==0 && probability.Records().at(unit.id).poolDecision==PoolDecision::Denied);
    // A genuinely revived human gets a new decision the next time they go down.
    unit.injury=Injury::Unhurt;probability.Tick({unit},.1f,chanceCfg);unit.injury=Injury::Dead;
    for(int i=0;i<20;++i) probability.Tick({unit},.1f,chanceCfg);
    assert(probability.Pools()==1);
    // Zero percent prevents additional pools even for an approved, displaced corpse.
    chanceCfg.poolChance=0;unit.center.x+=2;
    for(int i=0;i<30;++i) probability.Tick({unit},.1f,chanceCfg);
    assert(probability.Pools()==1);
    // Approved decisions keep the native floor retry path without another chance roll.
    chanceCfg.poolChance=100;probability.Reset();unit=Human(Injury::Unhurt);
    probability.Tick({unit},.1f,chanceCfg);unit.injury=Injury::Dead;
    int attempts=0;
    for(int i=0;i<40;++i) for(const auto& c:probability.Tick({unit},.1f,chanceCfg))
        if(c.kind==Command::PoolStart) {++attempts; chanceCfg.poolChance=1; probability.RejectPool(c.human,c.effect);}
    assert(attempts==2 && probability.Records().at(unit.id).poolDecision==PoolDecision::Allowed);
    // Live enemy/player root travel must work even when the animated skeleton is missing
    // or not updated, and a tiny positive hit must not suppress confirmed light injury.
    Settings rootCfg; rootCfg.footprints=false; rootCfg.maxDrops=120; rootCfg.bleedSeconds=8;
    Model rootModel; auto walker=Human(Injury::Unhurt);
    walker.pose=false; walker.rootValid=true; walker.root={0,0,0};
    rootModel.Tick({walker},.05f,rootCfg);
    rootModel.AddHit({walker.id,walker.identity,Region::Torso,true,1,false},rootCfg);
    walker.injury=Injury::Light;
    int walkingDrops=0;
    for(int i=0;i<100;++i) {
        walker.root.x+=.06f;
        for(const auto& c:rootModel.Tick({walker},.05f,rootCfg)) if(c.kind==Command::Drop) {
            assert(c.walkingRoot && c.scale>.25f && !c.footprint);
            assert(c.position.y==0.f); ++walkingDrops;
        }
    }
    assert(walkingDrops>=5);
    // Stationary root cannot paint even if bones jitter.
    walker.pose=true;
    for(int i=0;i<30;++i) {
        walker.center.x+=(i%2?.25f:-.25f);walker.anchor.fill(walker.center);
        for(const auto& c:rootModel.Tick({walker},.05f,rootCfg)) assert(c.kind!=Command::Drop);
    }
    // After the configured bleed duration, walking does not create an endless trail.
    for(int i=0;i<100;++i) rootModel.Tick({walker},.05f,rootCfg);
    for(int i=0;i<40;++i) {walker.root.x+=.06f; assert(rootModel.Tick({walker},.05f,rootCfg).empty());}
    // A later hit refreshes even if the injury remains light.
    rootModel.AddHit({walker.id,walker.identity,Region::Torso,true,1,false},rootCfg);
    int refreshed=0;
    for(int i=0;i<40;++i) {walker.root.x+=.06f; for(const auto& c:rootModel.Tick({walker},.05f,rootCfg)) if(c.kind==Command::Drop) ++refreshed;}
    assert(refreshed>0);
    // Failed floor/spawn attempts do not consume the entire decal budget, and no marks
    // bridge a fog gap. Initially injured units can bleed without a hit notification.
    rootModel.Reset();rootCfg.maxDrops=1;walker=Human(Injury::Heavy);walker.pose=false;walker.rootValid=true;
    for(int i=0;i<40;++i) {
        walker.root.x+=.08f;
        for(const auto& c:rootModel.Tick({walker},.05f,rootCfg)) if(c.kind==Command::Drop) rootModel.RejectDrop();
    }
    assert(rootModel.Drops()==0);
    walker.visible=false;walker.root.x+=20;assert(rootModel.Tick({walker},.05f,rootCfg).empty());
    walker.visible=true;assert(rootModel.Tick({walker},.05f,rootCfg).empty());
    for(int i=0;i<40;++i) {walker.root.x+=.08f;rootModel.Tick({walker},.05f,rootCfg);}
    assert(rootModel.Drops()==1);
    // Regression for the user's concealed wall-penetration target: local server HP
    // and root are authoritative even while the client has no usable pose.
    Settings hiddenCfg; hiddenCfg.footprints=false; hiddenCfg.bleedSeconds=8;
    Model hiddenModel; auto concealed=Human(Injury::Unhurt);
    concealed.visible=false; concealed.pose=false; concealed.rootValid=true;
    concealed.hiddenTrail=true; concealed.serverHealthValid=true;concealed.serverHealth=100;
    hiddenModel.Tick({concealed},.05f,hiddenCfg);
    concealed.injury=Injury::Light;concealed.serverHealth=41.6f;
    int concealedDrops=0;
    for(int i=0;i<100;++i) {
        concealed.root.x+=.06f;
        for(const auto& c:hiddenModel.Tick({concealed},.05f,hiddenCfg)) if(c.kind==Command::Drop) {
            assert(c.walkingRoot); ++concealedDrops;
        }
    }
    assert(concealedDrops>5);
    // Same-severity confirmed HP loss extends bleeding without a client damage event.
    const float oldRemaining=hiddenModel.Records().at(concealed.id).injuryBleedRemaining;
    concealed.serverHealth=40.f;hiddenModel.Tick({concealed},.05f,hiddenCfg);
    assert(hiddenModel.Records().at(concealed.id).injuryBleedRemaining>oldRemaining+1.f);
    // A disabled hidden-trail option or stale/unavailable server data suppresses unseen marks.
    concealed.hiddenTrail=false;
    for(int i=0;i<30;++i) {concealed.root.x+=.08f;assert(hiddenModel.Tick({concealed},.05f,hiddenCfg).empty());}
    // Hidden deaths do not create pools; visible ragdolls still use ordinary logic.
    concealed.hiddenTrail=true;concealed.injury=Injury::Dead;concealed.serverHealth=0;
    for(int i=0;i<30;++i) assert(hiddenModel.Tick({concealed},.05f,hiddenCfg).empty());
    assert(hiddenModel.Pools()==0);
    // A player and an enemy are represented identically; no team filter in the model.
    // Both initialized wounded, no hit callback required. Mixed trail has consecutive
    // non-footprints and footprint marks; selected foot sides alternate independently.
    Settings mix; mix.maxDrops=150; mix.bleedSeconds=90;
    Model both; auto a=Human(Injury::Heavy),b=a; b.id=55;b.identity=202;b.center.z=5;b.anchor.fill(b.center);
    both.Tick({a,b},.05f,mix);
    int count[2]={},feet[2]={},lastSide[2]={-1,-1}; bool repeated=false; int lastKind[2]={-1,-1};
    for(int i=0;i<250;++i) {
        a.center.x+=.08f;b.center.x+=.08f;a.anchor.fill(a.center);b.anchor.fill(b.center);
        for(const auto& c:both.Tick({a,b},.05f,mix)) if(c.kind==Command::Drop) {
            int k=c.human==a.id?0:1; ++count[k];
            if(lastKind[k]==int(c.footprint!=0)) repeated=true;
            lastKind[k]=int(c.footprint!=0);
            if(c.footprint) {
                ++feet[k]; int side=c.footprint>=3;
                assert(c.footprint<=4 && side!=lastSide[k]);lastSide[k]=side;
                assert(std::abs(c.position.z-(k?5.f:0.f))>.09f);
            }
        }
    }
    for(int k=0;k<2;++k) assert(count[k]>15 && feet[k]>4 && feet[k]<count[k]-4);
    assert(repeated);
    // Downed bodies should never leave walking footprints, even when chance is 100%.
    mix.footprintChance=1.f; Model downed; a=Human(Injury::Heavy);downed.Tick({a},.1f,mix);
    downed.AddHit({a.id,a.identity,Region::Torso,true,100,false},mix);
    a.injury=Injury::Dead;int downDrops=0;
    for(int i=0;i<100;++i) {
        a.center.x+=.1f;a.anchor.fill(a.center);
        for(const auto& c:downed.Tick({a},.1f,mix)) if(c.kind==Command::Drop) {assert(!c.footprint); ++downDrops;}
    }
    assert(downDrops>0);
    assert(std::abs(MovementFactor(Injury::Light,.1f,.25f)-.9f)<.0001f);
    assert(MovementFactor(Injury::Heavy,.1f,.25f)==.75f);
    assert(MovementFactor(Injury::Unhurt,.1f,.25f)==1.f);
    assert(MovementFactor(Injury::Dead,.1f,.25f)==1.f);
    std::cout<<"EWBS blood model tests passed\n";
}
