// EWBS - 0.2 experimental native ground-blood milestone.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <string>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <atomic>

#include "compat/Game.h"
#include "blood/Controller.h"
#include "blood/Replay.h"
#include "death/Controller.h"
#include "debug/Overlay.h"
#include "dk2ml.hpp"

DK2ML_PLUGIN_MANIFEST(DK2ML_API_VERSION, "EWBS", "0.5.3", "Caught_You_Lackin/BET", "", 116);

namespace {

const DK2ML_API* g_api = nullptr;
dk2ml::Enum StateRunning{"GameClient::eCGameState", "CGAMESTATE_RUNNING"};

bool g_overlay = false;
int g_mode=0; // diagnostic by default; native calls require explicit opt-in
int g_missionMode=-1;
int g_probeKey=VK_F6;
bool g_probeWasDown=false;
bool g_deathEnabled=false; // experimental, opt in
int g_deathChance=25;
int g_deathKey=VK_F8;
bool g_deathWasDown=false;
ewbs::blood::Settings g_blood;
// Server callback may run off the client thread. Publish one immutable packed setting.
std::atomic<uint32_t> g_mobility{0};
std::atomic<unsigned> g_lightCalls{0},g_heavyCalls{0};
bool g_serverReady=false;
bool g_mobilityReady=false, g_reportLight=false, g_reportHeavy=false;
bool g_showHidden = false;
int g_hotkey = VK_F7;
bool g_hotkeyWasDown = false;
std::wstring g_settings;

void Save(const DK2ML_Option*, void*)
{
    if (g_settings.empty()) {
        return;
    }
    auto write = [](const wchar_t* key, int value) {
        WritePrivateProfileStringW(L"settings", key, std::to_wstring(value).c_str(), g_settings.c_str());
    };
    write(L"overlay", g_overlay);
    write(L"showHidden", g_showHidden);
    write(L"hotkey", g_hotkey);
    write(L"mode",g_mode); write(L"probeKey",g_probeKey);
    write(L"pools",g_blood.pools); write(L"trails",g_blood.trails); write(L"customPools",g_blood.customPools);
    write(L"hiddenTrails",g_blood.hiddenTrails);
    write(L"footprints",g_blood.footprints); write(L"mobility",g_blood.mobility);
    write(L"poolChance",g_blood.poolChance);
    write(L"deathEnabled",g_deathEnabled);write(L"deathChance",g_deathChance);write(L"deathKey",g_deathKey);
    write(L"maxPools",g_blood.maxPools); write(L"maxDrops",g_blood.maxDrops);
    auto writeFloat=[](const wchar_t* key,float value) {
        WritePrivateProfileStringW(L"settings",key,std::to_wstring(value).c_str(),g_settings.c_str());
    };
    writeFloat(L"armEdge",g_blood.armEdge); writeFloat(L"poolScale",g_blood.poolScale);
    writeFloat(L"growthSeconds",g_blood.growthSeconds); writeFloat(L"trailSpacing",g_blood.trailSpacing);
    writeFloat(L"footprintChance",g_blood.footprintChance); writeFloat(L"footprintSize",g_blood.footprintSize);
    writeFloat(L"lightSlow",g_blood.lightSlow); writeFloat(L"heavySlow",g_blood.heavySlow);
    writeFloat(L"bleedSeconds",g_blood.bleedSeconds); writeFloat(L"trailSize",g_blood.trailSize);
}

void Load()
{
    if (!g_api->GetConfigDir()[0]) {
        return;
    }
    g_settings = std::wstring(g_api->GetConfigDir()) + L"settings.ini";
    g_overlay = GetPrivateProfileIntW(L"settings", L"overlay", g_overlay, g_settings.c_str()) != 0;
    g_showHidden = GetPrivateProfileIntW(L"settings", L"showHidden", g_showHidden, g_settings.c_str()) != 0;
    g_hotkey = GetPrivateProfileIntW(L"settings", L"hotkey", g_hotkey, g_settings.c_str());
    auto get=[](const wchar_t* key,int def) {return static_cast<int>(GetPrivateProfileIntW(L"settings",key,def,g_settings.c_str()));};
    auto getFloat=[](const wchar_t* key,float def,float lo,float hi) {
        wchar_t buf[32]={}; GetPrivateProfileStringW(L"settings",key,L"",buf,32,g_settings.c_str());
        float x=buf[0]?static_cast<float>(std::wcstod(buf,nullptr)):def;
        return std::isfinite(x)?std::clamp(x,lo,hi):def;
    };
    g_mode=std::clamp(get(L"mode",0),0,2);
    g_probeKey=get(L"probeKey",VK_F6);
    g_deathEnabled=get(L"deathEnabled",0)!=0;g_deathChance=std::clamp(get(L"deathChance",25),0,100);g_deathKey=get(L"deathKey",VK_F8);
    g_blood.pools=get(L"pools",1)!=0; g_blood.trails=get(L"trails",1)!=0; g_blood.customPools=get(L"customPools",1)!=0;
    g_blood.hiddenTrails=get(L"hiddenTrails",1)!=0;
    g_blood.footprints=get(L"footprints",1)!=0; g_blood.mobility=get(L"mobility",1)!=0;
    g_blood.footprintChance=getFloat(L"footprintChance",.4f,0.f,1.f);
    g_blood.footprintSize=getFloat(L"footprintSize",.18f,.08f,.32f);
    g_blood.lightSlow=getFloat(L"lightSlow",.10f,0.f,.5f);
    g_blood.heavySlow=getFloat(L"heavySlow",.25f,0.f,.5f);
    g_blood.poolChance=std::clamp(get(L"poolChance",100),0,100);
    g_blood.maxPools=std::clamp(get(L"maxPools",32),1,48);
    g_blood.maxDrops=std::clamp(get(L"maxDrops",120),1,150);
    g_blood.armEdge=getFloat(L"armEdge",.15f,.08f,.30f);
    g_blood.poolScale=getFloat(L"poolScale",.52f,.15f,.7f);
    g_blood.growthSeconds=getFloat(L"growthSeconds",7.f,2.f,20.f);
    g_blood.trailSpacing=getFloat(L"trailSpacing",.26f,.15f,1.f);
    g_blood.bleedSeconds=getFloat(L"bleedSeconds",32.f,8.f,90.f);
    g_blood.trailSize=getFloat(L"trailSize",1.f,.5f,1.8f);
}

void AddOptions()
{
    DK2ML_Option deathHdr={sizeof(DK2ML_Option),DK2ML_OPTION_HEADER,"Post-death animation (experimental)"};
    DK2ML_Option deathOn={sizeof(DK2ML_Option),DK2ML_OPTION_BOOL,"Enable death animation","Requires EWBS-compatible Euphoria bridge; enemies only",&g_deathEnabled};
    DK2ML_Option deathPct={sizeof(DK2ML_Option),DK2ML_OPTION_INT,"Death animation chance","One roll per eligible settled enemy",&g_deathChance,0.f,100.f,"%d%%"};
    DK2ML_Option deathKey={sizeof(DK2ML_Option),DK2ML_OPTION_KEY,"Death animation test key","Cycles clips, including on the same corpse after its previous animation ends",&g_deathKey};
    g_api->AddOption(&deathHdr);
    for(auto* o:{&deathOn,&deathPct,&deathKey}){o->onChange=Save;g_api->AddOption(o);}
    static const char* choices[]={"Diagnostics only","Native rendering probe","Automatic blood (experimental)"};
    DK2ML_Option mode={sizeof(DK2ML_Option),DK2ML_OPTION_CHOICE,"Mode (restart mission)","Automatic effects or manual rendering test", &g_mode};
    mode.choices=choices; mode.choiceCount=3; mode.onChange=Save; g_api->AddOption(&mode);
    DK2ML_Option probe={sizeof(DK2ML_Option),DK2ML_OPTION_KEY,"Probe key","Each press tests pool, trail and footprint, then cleanup", &g_probeKey};
    probe.onChange=Save; g_api->AddOption(&probe);
    DK2ML_Option header = {sizeof(DK2ML_Option), DK2ML_OPTION_HEADER, "EWBS debug"};
    DK2ML_Option overlay = {sizeof(DK2ML_Option), DK2ML_OPTION_BOOL, "Overlay",
                            "Bones, injury state and hits. Hits are logged either way", &g_overlay};
    DK2ML_Option hidden = {sizeof(DK2ML_Option), DK2ML_OPTION_BOOL, "Show characters in fog",
                           "Reveals enemies you can't see", &g_showHidden};
    DK2ML_Option key = {sizeof(DK2ML_Option), DK2ML_OPTION_KEY, "Overlay key", nullptr, &g_hotkey};
    overlay.onChange = hidden.onChange = key.onChange = Save;
    DK2ML_Option pool={sizeof(DK2ML_Option),DK2ML_OPTION_BOOL,"Pools",nullptr,&g_blood.pools};
    DK2ML_Option poolChance={sizeof(DK2ML_Option),DK2ML_OPTION_INT,"Blood pool spawn chance","One probability roll per downed character; 0% disables new pools, 100% keeps the original behavior",&g_blood.poolChance,0.f,100.f,"%d%%"};
    DK2ML_Option hiddenTrails={sizeof(DK2ML_Option),DK2ML_OPTION_BOOL,"Trails from hidden enemies","Local single-player only. May reveal movement through fog; pools still require visibility.",&g_blood.hiddenTrails};
    DK2ML_Option trail={sizeof(DK2ML_Option),DK2ML_OPTION_BOOL,"Trails",nullptr,&g_blood.trails};
    DK2ML_Option art={sizeof(DK2ML_Option),DK2ML_OPTION_BOOL,"Custom pool artwork","New irregular pools instead of vanilla impact mark",&g_blood.customPools};
    DK2ML_Option trailSize={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Trail size multiplier",nullptr,&g_blood.trailSize,.5f,1.8f,"%.2f"};
    DK2ML_Option arm={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Arm threshold (m)","Lateral estimate, not true bullet bone detection",&g_blood.armEdge,.08f,.30f,"%.2f"};
    DK2ML_Option size={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Pool scale",nullptr,&g_blood.poolScale,.15f,.7f,"%.2f"};
    DK2ML_Option grow={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Pool growth duration",nullptr,&g_blood.growthSeconds,2.f,20.f,"%.1f s"};
    DK2ML_Option spacing={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Trail spacing",nullptr,&g_blood.trailSpacing,.15f,1.f,"%.2f m"};
    DK2ML_Option bleed={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Bleeding time",nullptr,&g_blood.bleedSeconds,8.f,90.f,"%.0f s"};
    DK2ML_Option pcap={sizeof(DK2ML_Option),DK2ML_OPTION_INT,"Pool budget per mission",nullptr,&g_blood.maxPools,1.f,48.f,"%d"};
    DK2ML_Option dcap={sizeof(DK2ML_Option),DK2ML_OPTION_INT,"Trail budget per mission",nullptr,&g_blood.maxDrops,1.f,150.f,"%d"};
    DK2ML_Option feet={sizeof(DK2ML_Option),DK2ML_OPTION_BOOL,"Bloody footprints","Mix directional shoe marks with regular blood drops",&g_blood.footprints};
    DK2ML_Option chance={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Footprint chance","Fraction of living trail marks chosen as footprints",&g_blood.footprintChance,0.f,1.f,"%.2f"};
    DK2ML_Option footSize={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Footprint scale",nullptr,&g_blood.footprintSize,.08f,.32f,"%.2f"};
    DK2ML_Option mobility={sizeof(DK2ML_Option),DK2ML_OPTION_BOOL,"Injury movement penalty","Players and enemies; local single-player only",&g_blood.mobility};
    DK2ML_Option light={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Light injury speed reduction","0.10 = 10% less than normal",&g_blood.lightSlow,0.f,.5f,"%.2f"};
    DK2ML_Option heavy={sizeof(DK2ML_Option),DK2ML_OPTION_FLOAT,"Heavy injury speed reduction","0.25 = 25% less than normal",&g_blood.heavySlow,0.f,.5f,"%.2f"};
    for (auto* opt : {&feet,&chance,&footSize,&mobility,&light,&heavy}) {opt->onChange=Save; g_api->AddOption(opt);}
    for (auto* opt : {&pool,&poolChance,&trail,&hiddenTrails,&art,&trailSize,&arm,&size,&grow,&spacing,&bleed,&pcap,&dcap}) {opt->onChange=Save;g_api->AddOption(opt);}
    for (DK2ML_Option* option : {&header, &overlay, &hidden, &key}) {
        g_api->AddOption(option);
    }
}

bool Running() { return g_api->GetGameState() == StateRunning.Get(); }

int MovePre(DK2ML_Regs* regs,void*) {
    regs->scratch[0]=1000;
    const uint32_t packed=g_mobility.load(std::memory_order_relaxed);
    if(!packed) return DK2ML_CALL_ORIGINAL;
    auto injury=ewbs::game::CommonInjury(dk2ml::Arg<const void*>(regs,0));
    if(injury==ewbs::blood::Injury::Light) {
        regs->scratch[0]=1000-(packed&0xffffu);
        if(regs->scratch[0]!=1000) g_lightCalls.fetch_add(1,std::memory_order_relaxed);
    } else if(injury==ewbs::blood::Injury::Heavy) {
        regs->scratch[0]=1000-(packed>>16);
        if(regs->scratch[0]!=1000) g_heavyCalls.fetch_add(1,std::memory_order_relaxed);
    }
    return DK2ML_CALL_ORIGINAL;
}
void MovePost(DK2ML_Regs* regs,void*) {
    const float speed=dk2ml::Result<float>(regs);
    if(regs->scratch[0]>=500 && regs->scratch[0]<1000 && std::isfinite(speed) && speed>0)
        dk2ml::SetResult(regs,speed*float(regs->scratch[0])*.001f);
}

int ServerUpdatePre(DK2ML_Regs* regs,void*) {
    regs->scratch[0]=ewbs::blood::controller::ServerEpoch();
    return DK2ML_CALL_ORIGINAL;
}
void ServerUpdatePost(DK2ML_Regs* regs,void*) {
    ewbs::blood::controller::CaptureServer(regs->scratch[0]);
}
void OnFrame(const DK2ML_Event*, void*)
{
    const bool down = g_api->IsGameFocused() && (GetAsyncKeyState(g_hotkey) & 0x8000) != 0;
    const bool chord = g_hotkey != VK_CONTROL && g_hotkey != VK_MENU &&
                       ((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU)) & 0x8000) != 0; // R27
    if (down && !g_hotkeyWasDown && !chord && !g_api->IsGameMenuOpen()) {
        g_overlay = !g_overlay;
        Save(nullptr, nullptr);
    }
    g_hotkeyWasDown = down;

    const bool probeDown=g_api->IsGameFocused()&&(GetAsyncKeyState(g_probeKey)&0x8000)!=0;
    const bool probeChord=((GetAsyncKeyState(VK_CONTROL)|GetAsyncKeyState(VK_MENU))&0x8000)!=0;
    const bool probePressed=probeDown&&!g_probeWasDown&&!probeChord&&!g_api->IsGameMenuOpen();
    g_probeWasDown=probeDown;
    if(Running() && g_missionMode<0) g_missionMode=g_mode;
    const bool replay=dk2ml::IsReplaying(g_api);
    const bool local=Running() && !replay && ewbs::game::LocalSinglePlayer();
    const bool deathDown=g_api->IsGameFocused()&&(GetAsyncKeyState(g_deathKey)&0x8000)!=0;
    const bool deathPressed=deathDown&&!g_deathWasDown&&!probeChord&&!g_api->IsGameMenuOpen();
    g_deathWasDown=deathDown;
    ewbs::death::Frame(Running(),local,replay,g_deathEnabled,g_deathChance,deathPressed,Running()?ewbs::game::TimeMs():-1);
    ewbs::blood::controller::SetServerSampling(local && g_serverReady && g_missionMode==2 && g_mode==2);
    if(local && g_mobilityReady && g_missionMode==2 && g_mode==2 && g_blood.mobility) {
        uint32_t l=uint32_t(std::lround(std::clamp(g_blood.lightSlow,0.f,.5f)*1000.f));
        uint32_t h=uint32_t(std::lround(std::clamp(g_blood.heavySlow,0.f,.5f)*1000.f));
        g_mobility.store(l|(h<<16),std::memory_order_relaxed);
    } else g_mobility.store(0,std::memory_order_relaxed);
    if(!g_reportLight && g_lightCalls.load(std::memory_order_relaxed)) {
        g_reportLight=true;g_api->Log("EWBS mobility: light injury speed hook applied");
    }
    if(!g_reportHeavy && g_heavyCalls.load(std::memory_order_relaxed)) {
        g_reportHeavy=true;g_api->Log("EWBS mobility: heavy injury speed hook applied");
    }
    if (Running()) {
        if(dk2ml::IsReplaying(g_api)) ewbs::blood::replay::PlaybackFrame(ewbs::game::TimeMs());
        else ewbs::blood::controller::Frame(g_blood,g_mode,probePressed);
    }
    if (g_overlay && Running() && !g_api->IsGameMenuOpen()) {
        ewbs::overlay::Draw(g_showHidden);
    }
}

int TakeDamagePre(DK2ML_Regs* regs, void*)
{
    void* human = dk2ml::Arg<void*>(regs, 0);
    const void* damage = dk2ml::Arg<const void*>(regs, 1); // a 104-byte struct by value: passed as a pointer
    if (human && damage && Running()) {
        ewbs::overlay::OnHit(human, damage,g_blood.armEdge);
        if(!dk2ml::IsReplaying(g_api)) ewbs::blood::controller::OnHit(human,damage,g_blood);
    }
    return DK2ML_CALL_ORIGINAL;
}

void OnMapLoaded(const DK2ML_Event*, void*)
{
    g_missionMode=-1;
    g_mobility.store(0,std::memory_order_relaxed);
    g_lightCalls.store(0,std::memory_order_relaxed); g_heavyCalls.store(0,std::memory_order_relaxed);
    g_reportLight=g_reportHeavy=false;
    ewbs::overlay::Reset();
    ewbs::blood::controller::Reset();
    ewbs::death::Reset();
    g_api->Log("map loaded");
}

} // namespace

DK2ML_EXPORT int DK2ML_PluginInit(const DK2ML_API* api, const DK2ML_PluginInfo*)
{
    g_api = api;
    Load();
    if (!ewbs::game::Resolve(api) || !ewbs::overlay::Resolve(api)) {
        return 1;
    }
    ewbs::blood::controller::Init(api);
    const bool ok = dk2ml::On(api, DK2ML_EVENT_FRAME, OnFrame) && dk2ml::On(api, DK2ML_EVENT_MAP_LOADED, OnMapLoaded) &&
                    dk2ml::Hook(api, ewbs::game::TakeDamageAddress(), TakeDamagePre);
    if (!ok) {
        return 2;
    }
    if(api->GetGameVersion()==116) {
        g_serverReady=dk2ml::Hook(api,ewbs::game::ServerUpdateAddress(),ServerUpdatePre,ServerUpdatePost);
        g_mobilityReady=dk2ml::Hook(api,ewbs::game::MoveSpeedAddress(),MovePre,MovePost);
    }
    api->Log("EWBS authoritative server snapshots: %s (local single-player only)",g_serverReady?"installed":"unavailable; client fallback");
    api->Log("EWBS mobility hook: %s (local single-player only)",g_mobilityReady?"installed":"unavailable; vanilla speed retained");
    ewbs::blood::replay::Init(api);
    ewbs::death::Init(api);
    AddOptions();
    api->Log("ready: EWBS 0.5.3 experimental, game version %d, overlay key %d", api->GetGameVersion(), g_hotkey);
    return 0;
}
