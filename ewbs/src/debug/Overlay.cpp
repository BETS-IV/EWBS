#include "Overlay.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <array>

#include "../compat/Game.h"
#include "dk2ml.hpp"

namespace ewbs::overlay {
namespace {

struct ImVec2 { float x, y; };

// ImGui's foreground list: nothing is a window, so the game keeps every click (R28)
dk2ml::Fn<void*()> ForegroundList{"?GetForegroundDrawList@ImGui@@YAPEAUImDrawList@@XZ"};
dk2ml::Fn<void(void*, const ImVec2&, const ImVec2&, uint32_t, float)> AddLine{"ImDrawList::AddLine"};
dk2ml::Fn<void(void*, const ImVec2&, float, uint32_t, int)> AddCircleFilled{"ImDrawList::AddCircleFilled"};
dk2ml::Fn<void(void*, const ImVec2&, uint32_t, const char*, const char*)> AddText{"ImDrawList::AddText"};

constexpr uint32_t kWhite = 0xFFFFFFFF, kBlack = 0xC0000000, kLeft = 0xFFFFFF00, kRight = 0xFF00A5FF,
                   kRed = 0xFF2020FF; // 0xAABBGGRR

constexpr int kHits = 32;
constexpr int kHitShownMs = 8000;

struct Hit {
    bool used;
    int timeMs;
    game::Damage damage;
    char text[48];
};

const DK2ML_API* g_api = nullptr;
Hit g_hits[kHits];
int g_nextHit = 0, g_hitCount = 0;
bool g_skeletonLogged = false;
struct WoundPreview {
    bool used=false; uint32_t id=0; uintptr_t identity=0;
    blood::Region region=blood::Region::Torso; bool front=false;
    Vec3 local{}; int time=0;
};
std::array<WoundPreview,128> g_wounds{};
const char* AnchorName(blood::Region r) {
    return r==blood::Region::LeftArm?"Bip001 L UpperArm":r==blood::Region::RightArm?"Bip001 R UpperArm":"Bip001 Spine1";
}

struct Frame {
    void* list;
    game::Camera camera;
    int windowHeight;
    bool showHidden;
    int humans;
};

bool ToScreen(const Frame& f, Vec3 p, ImVec2* out)
{
    Vec2 s;
    if (!Project(f.camera.view, f.camera.proj, f.camera.viewport, f.windowHeight, p, &s)) {
        return false;
    }
    *out = {s.x, s.y};
    return true;
}

void Text(void* list, ImVec2 at, uint32_t color, const char* text)
{
    const ImVec2 shadow = {at.x + 1, at.y + 1};
    AddText(list, shadow, kBlack, text, nullptr);
    AddText(list, at, color, text, nullptr);
}

int FindBone(const game::Bone* bones, int count, const char* name)
{
    for (int i = 0; i < count; ++i) {
        if (std::strncmp(bones[i].name, name, 47) == 0) {
            return i;
        }
    }
    return -1;
}

// Once per mission: what the classifier and the pose sampler rely on.
void LogSkeleton(const game::Human& h, const game::Bone* bones, int count)
{
    static const char* const kNeeded[] = {"Bip001 Pelvis",     "Bip001 Spine1",     "Bip001 Head",
                                          "Bip001 L UpperArm", "Bip001 R UpperArm", "Bip001 L Thigh",
                                          "Bip001 R Thigh"};
    int missing = 0;
    for (const char* name : kNeeded) {
        if (FindBone(bones, count, name) < 0) {
            g_api->Log("skeleton: missing bone '%s'", name);
            ++missing;
        }
    }
    const int pelvis = FindBone(bones, count, "Bip001 Pelvis");
    const int l = FindBone(bones, count, "Bip001 L UpperArm"), r = FindBone(bones, count, "Bip001 R UpperArm");
    // leftSign must be positive: it says m_left really points to the character's left
    g_api->Log("skeleton: nodes=%d missing=%d leftSign=%+.3f pelvisAboveFeet=%.2f maxHealth=%d", count, missing,
               l >= 0 && r >= 0 ? Dot(bones[l].world - bones[r].world, h.left) : 0.0f,
               pelvis >= 0 ? bones[pelvis].world.y - h.origin.y : -1.0f, h.maxHealth);
}

void DrawHuman(void* human, void* user)
{
    Frame& f = *static_cast<Frame*>(user);
    const game::Human h = game::Read(human);
    if (h.hidden && !f.showHidden) {
        return; // don't reveal what the fog of war hides
    }
    game::Bone bones[game::kMaxNodes];
    const int count = game::Bones(human, h, bones);
    if (count == 0) {
        return;
    }
    ++f.humans;
    if (!g_skeletonLogged) {
        g_skeletonLogged = true;
        LogSkeleton(h, bones, count);
    }

    for (int i = 0; i < count; ++i) {
        const int p = bones[i].parent;
        ImVec2 a, b;
        // body bones only: weapon and prop nodes would hide the figure
        if (p < 0 || std::strncmp(bones[i].name, "Bip001 ", 7) != 0 || std::strncmp(bones[p].name, "Bip001", 6) != 0 ||
            !ToScreen(f, bones[p].world, &a) || !ToScreen(f, bones[i].world, &b)) {
            continue;
        }
        const bool left = std::strncmp(bones[i].name, "Bip001 L ", 9) == 0;
        const bool right = std::strncmp(bones[i].name, "Bip001 R ", 9) == 0;
        AddLine(f.list, a, b, left ? kLeft : right ? kRight : kWhite, 1.5f);
    }

    // Diagnostic bone-local surface-offset markers (not actual engine decals).
    // Recalculate using the current pose, including the Euphoria-modified pose.
    for(const auto& wound:g_wounds) {
        if(!wound.used||wound.id!=h.id||wound.identity!=reinterpret_cast<uintptr_t>(human)) continue;
        int i=FindBone(bones,count,AnchorName(wound.region));
        ImVec2 point;
        if(i>=0 && ToScreen(f,bones[i].world+BasisToWorld(bones[i].basis,wound.local),&point)) {
            AddCircleFilled(f.list,point,5.f,0xFF101010,12);
            AddCircleFilled(f.list,point,3.5f,0xFFFF30DF,12);
        }
    }
    const int head = FindBone(bones, count, "Bip001 Head");
    ImVec2 at;
    if (head >= 0 && ToScreen(f, bones[head].world, &at)) {
        char label[64];
        std::snprintf(label, sizeof(label), "#%u %s %.0f/%d", h.id, game::InjuryName(h.injury), h.health, h.maxHealth);
        Text(f.list, {at.x - 40, at.y - 24}, h.injury > 0 ? kRed : kWhite, label);
    }
}

} // namespace

bool Resolve(const DK2ML_API* api)
{
    g_api = api; // bindings are resolved by game::Resolve (one registry for the DLL)
    return ForegroundList && AddLine && AddCircleFilled && AddText;
}

void Reset()
{
    for (Hit& hit : g_hits) {
        hit.used = false;
    }
    g_nextHit = g_hitCount = 0;
    g_skeletonLogged = false;
    g_wounds={};
}

void OnHit(void* human, const void* raw,float armEdge)
{
    const game::Damage d = game::ReadDamage(raw);
    const game::Human h = game::Read(human); // m_health is already the health after this hit

    game::Bone bones[game::kMaxNodes];
    const int count = game::Bones(human, h, bones);
    const int pelvis = FindBone(bones, count, "Bip001 Pelvis");
    const ShotSide s = ClassifyShot(d.from, d.hit, pelvis >= 0 ? bones[pelvis].world : h.origin, h.left, h.forward);

    if(d.amount>0 && std::isfinite(d.amount) && !d.shield && !h.hidden && s.valid) {
        ShotSide scaled=s;
        if(std::isfinite(h.scale)&&h.scale>.25f) scaled.side/=h.scale;
        auto region=blood::Classify(scaled,armEdge);
        const int i=FindBone(bones,count,AnchorName(region));
        if(i>=0) {
            const float radius=region==blood::Region::Torso?.12f:.075f;
            Vec3 outward=Normalized(Vec3{d.from.x-d.hit.x,0,d.from.z-d.hit.z});
            Vec3 offset=outward*radius;
            if(region!=blood::Region::Torso) {
                const int end=FindBone(bones,count,region==blood::Region::LeftArm?"Bip001 L Forearm":"Bip001 R Forearm");
                if(end>=0) offset=offset+(bones[end].world-bones[i].world)*.5f;
            }
            const Vec3 local=WorldToBasis(bones[i].basis,offset);
            if(blood::Finite(local)) {
                WoundPreview* slot=nullptr; WoundPreview* oldest=nullptr; int owned=0;
                for(auto& w:g_wounds) {
                    if(w.used&&w.id==h.id&&w.identity==reinterpret_cast<uintptr_t>(human)) {
                        ++owned; if(!oldest||w.time<oldest->time) oldest=&w;
                        if(w.region==region&&w.front==s.front) slot=&w;
                    }
                }
                if(!slot && owned>=4) slot=oldest;
                if(!slot) for(auto& w:g_wounds) if(!w.used) {slot=&w;break;}
                if(!slot) slot=&*std::min_element(g_wounds.begin(),g_wounds.end(),[](const auto& a,const auto& b){return a.time<b.time;});
                *slot={true,h.id,reinterpret_cast<uintptr_t>(human),region,s.front,local,game::TimeMs()};
            }
        }
    }
    Hit& hit = g_hits[g_nextHit];
    g_nextHit = (g_nextHit + 1) % kHits;
    ++g_hitCount;
    hit.used = true;
    hit.timeMs = game::TimeMs();
    hit.damage = d;
    std::snprintf(hit.text, sizeof(hit.text), "%.0f %s %+.2f h=%.2f%s", d.amount,
                  !s.valid ? "no-dir" : s.front ? "front" : "back", s.side, d.hit.y - h.origin.y,
                  d.shield ? " shield" : "");

    g_api->Log("hit id=%u t=%d dmg=%.1f hp=%.1f/%d %s hitPos=(%.2f %.2f %.2f) fromPos=(%.2f %.2f %.2f) "
               "feetY=%.2f height=%.3f side=%+.3f face=%s valid=%d shield=%d armor=%d crit=%d",
               h.id, hit.timeMs, d.amount, h.health, h.maxHealth, game::InjuryName(h.injury), d.hit.x, d.hit.y,
               d.hit.z, d.from.x, d.from.y, d.from.z, h.origin.y, d.hit.y - h.origin.y, s.side,
               s.front ? "front" : "back", s.valid, d.shield, d.armor, d.crit);
}

void Draw(bool showHidden)
{
    Frame f{};
    f.showHidden = showHidden;
    RECT rect{};
    HWND window = static_cast<HWND>(g_api->GetGameWindow());
    if (!window || !GetClientRect(window, &rect) || !game::GetCamera(&f.camera)) {
        return;
    }
    f.windowHeight = rect.bottom;
    f.list = ForegroundList();
    if (!f.list) {
        return;
    }
    game::ForEachHuman(DrawHuman, &f);

    const int now = game::TimeMs();
    for (const Hit& hit : g_hits) {
        const int age = now - hit.timeMs;
        ImVec2 at, from;
        if (!hit.used || age < 0 || age > kHitShownMs || !ToScreen(f, hit.damage.hit, &at)) {
            continue; // age < 0: the replay went back
        }
        // the last metre of the shot, toward the hit
        const Vec3 d = hit.damage.from - hit.damage.hit;
        const float len = std::sqrt(Dot(d, d));
        if (len > 0.05f && ToScreen(f, hit.damage.hit + d * (1.0f / len), &from)) {
            AddLine(f.list, from, at, kRed, 2.0f);
        }
        AddCircleFilled(f.list, at, 4.0f, kRed, 12);
        Text(f.list, {at.x + 8, at.y - 6}, kWhite, hit.text);
    }

    char status[96];
    std::snprintf(status, sizeof(status), "EWBS debug: %d chars, %d hits; magenta = wound anchor", f.humans, g_hitCount);
    Text(f.list, {12, 120}, kWhite, status);
}

} // namespace ewbs::overlay
