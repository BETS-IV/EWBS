#include "Game.h"

#include <cmath>

#include "dk2ml.hpp"

namespace ewbs::game {
namespace {

dk2ml::Fn<void(void* human, const void* damage)> TakeDamage{"Human_Client::TakeDamage"};
dk2ml::Fn<void(void*,uint64_t)> ServerUpdate{"?Update@GameServer@@UEAAX_K@Z",dk2ml::Optional};
dk2ml::Global<uint8_t> ServerHumans{"?typeList@Human_Server@@2V?$LinkedList@VHuman_Server@@@@A",dk2ml::Optional};
dk2ml::Field<void*> SL_head{"LinkedList<Human_Server>","head",dk2ml::Optional};
dk2ml::Field<void*> SL_next{"LinkedList<Human_Server>","next",dk2ml::Optional};
dk2ml::Field<void*> SL_owner{"LinkedList<Human_Server>","owner",dk2ml::Optional};
dk2ml::Fn<float(const void*)> DefaultMoveSpeed{"?GetDefaultMoveSpeed@Human_Server@@QEBAMXZ",dk2ml::Optional};
dk2ml::Fn<bool(const void*)> IsCoopGame{"?Net_IsCoopGame@GameClient@@QEBA_NXZ",dk2ml::Optional};
dk2ml::Fn<int(int health, int maxHealth)> GetInjuryType{"Human_GetInjuryType"};

dk2ml::Global<void*> g_pGameClient{"g_pGameClient"};
dk2ml::Global<void*> g_pGameCommon{"g_pGameCommon"};
dk2ml::Global<uint8_t> typeList{"Human_Client::typeList"};
dk2ml::Field<void*> LL_head{"LinkedList<Human_Client>", "head"};
dk2ml::Field<void*> LL_next{"LinkedList<Human_Client>", "next"};
dk2ml::Field<void*> LL_owner{"LinkedList<Human_Client>", "owner"};
dk2ml::Field<int> GC_gameTime{"GameCommon", "m_gameTime"};

dk2ml::Field<uint32_t> E_id{"Entity_Common", "m_id"};
dk2ml::Field<float> E_health{"Entity_Common", "m_health"};
dk2ml::Field<void*> E_template{"Entity_Common", "m_pTemplate"};
dk2ml::Field<Vec3> E_origin{"Entity_Common", "m_origin"};
dk2ml::Field<Vec3> E_left{"Entity_Common", "m_left"};
dk2ml::Field<Vec3> E_up{"Entity_Common", "m_up"};
dk2ml::Field<Vec3> E_forward{"Entity_Common", "m_forward"};
dk2ml::Field<float> E_scale{"Entity_Common", "m_scale"};
dk2ml::Field<uint8_t> T_physical{"Entity_Template", "physicalParams"};
dk2ml::Field<int> P_health{"sPhysicalParams", "health"};
dk2ml::Field<void*> EC_animMgr{"Entity_Client", "m_pAnimManager"};
dk2ml::Field<bool> EC_hidden{"Entity_Client", "m_bHiddenInFOW"};

dk2ml::Field<int> Sk_numNodes{"KHM::sSkeleton", "numNodes"};
dk2ml::Field<uint8_t> Sk_nodes{"KHM::sSkeleton", "nodes"};
dk2ml::Field<uint8_t> Sk_attachments{"KHM::sSkeleton", "lAttachments"};
dk2ml::TypeSize NodeSize{"KHM::sSkeletonNode"};
dk2ml::Field<Mat34> N_global{"KHM::sSkeletonNode", "matGlobal"};
dk2ml::Field<char> N_name{"KHM::sSkeletonNode", "sNodeName"};
dk2ml::Field<char*> N_parent{"KHM::sSkeletonNode", "pParent"};

dk2ml::Field<uint8_t> C_camera{"GameClient", "m_camera"};
dk2ml::Field<int> C_viewport{"GameClient", "m_viewport"};
dk2ml::Field<Mat44> Cam_view{"Camera", "m_matView"};
dk2ml::Field<Mat44> Cam_proj{"Camera", "m_matProjection"};
dk2ml::TypeSize Matrix34Size{"Matrix3x4"};
dk2ml::TypeSize MatrixSize{"Matrix"};

dk2ml::Field<float> D_damage{"Entity_Common::Damage", "damage"};
dk2ml::Field<Vec3> D_from{"Entity_Common::Damage", "fromPos"};
dk2ml::Field<Vec3> D_hit{"Entity_Common::Damage", "hitPos"};
dk2ml::Field<bool> D_shield{"Entity_Common::Damage", "flag_shieldHit"};
dk2ml::Field<bool> D_armor{"Entity_Common::Damage", "flag_armorHit"};
dk2ml::Field<bool> D_crit{"Entity_Common::Damage", "flag_critHit"};

dk2ml::Enum InjuryNone{"eHumanInjuryType", "HUMAN_INJURY_NONE"};
dk2ml::Enum InjuryLight{"eHumanInjuryType", "HUMAN_INJURY_LIGHT"};
dk2ml::Enum InjuryHeavy{"eHumanInjuryType", "HUMAN_INJURY_HEAVY"};
dk2ml::Enum InjuryDead{"eHumanInjuryType", "HUMAN_INJURY_DEAD"};
dk2ml::Enum InjuryIncap{"eHumanInjuryType", "HUMAN_INJURY_INCAPACITATED"};

int g_maxNodes = 0;

} // namespace

bool Resolve(const DK2ML_API* api)
{
    if (!dk2ml::ResolveAll(api)) {
        return false;
    }
    const int bytes = Sk_attachments.Offset() - Sk_nodes.Offset();
    g_maxNodes = bytes / static_cast<int>(NodeSize.Get());
    const bool ok = g_maxNodes >= 1 && g_maxNodes <= kMaxNodes && Matrix34Size.Get() == sizeof(Mat34) &&
                    MatrixSize.Get() == sizeof(Mat44);
    api->Log("layout check: %s (nodes=%d node=%u mat34=%u mat44=%u)", ok ? "ok" : "FAILED", g_maxNodes,
             NodeSize.Get(), Matrix34Size.Get(), MatrixSize.Get());
    return ok;
}

void* TakeDamageAddress() { return TakeDamage.Address(); }
void* MoveSpeedAddress() { return DefaultMoveSpeed.Address(); }
void* ServerUpdateAddress() {
    return ServerUpdate && ServerHumans.Resolved() && SL_head.Resolved() && SL_next.Resolved() && SL_owner.Resolved()
        ? ServerUpdate.Address():nullptr;
}
bool LocalSinglePlayer() {
    // Fail closed if the version-specific network check cannot be resolved.
    const void* client=*g_pGameClient;
    return client && IsCoopGame && !IsCoopGame(client);
}

bool GetCamera(Camera* out)
{
    auto* client = static_cast<char*>(*g_pGameClient);
    if (!client) {
        return false;
    }
    void* camera = client + C_camera.Offset();
    out->view = Cam_view(camera);
    out->proj = Cam_proj(camera);
    const int* viewport = &C_viewport(client);
    for (int i = 0; i < 4; ++i) {
        out->viewport[i] = viewport[i];
    }
    return out->viewport[2] > 0 && out->viewport[3] > 0;
}

void* Client() { return *g_pGameClient; }

blood::Injury ReadInjury(const Human& h) {
    using I=blood::Injury;
    if (h.injury==InjuryNone.Get()) return I::Unhurt;
    if (h.injury==InjuryLight.Get()) return I::Light;
    if (h.injury==InjuryHeavy.Get()) return I::Heavy;
    if (h.injury==InjuryDead.Get()) return I::Dead;
    if (h.injury==InjuryIncap.Get()) return I::Incap;
    return I::Unknown;
}

int TimeMs()
{
    void* common = *g_pGameCommon;
    return common ? GC_gameTime(common) : 0;
}

void ForEachHuman(void (*fn)(void*, void*), void* user)
{
    void* list = typeList.Address();
    void* head = LL_head(list);
    int guard = 0;
    for (void* n = LL_next(list); n && n != head && guard < 2048; n = LL_next(n), ++guard) {
        if (void* human = LL_owner(n)) {
            fn(human, user);
        }
    }
}

namespace {
void ReadCommonInjury(const void* h,Human& r) {
    r.health=E_health(h);
    if(auto* t=static_cast<const char*>(E_template(h))) r.maxHealth=P_health(t+T_physical.Offset());
    r.injury=-1;
    if(r.maxHealth>0 && std::isfinite(r.health) && r.health>-1000000.f && r.health<1000000.f) {
        const int hp=static_cast<int>(r.health>0 ? std::ceil(r.health) : r.health);
        r.injury=GetInjuryType(hp,r.maxHealth);
    }
}
}
blood::Injury CommonInjury(const void* h) {
    if(!h) return blood::Injury::Unknown;
    Human r{}; ReadCommonInjury(h,r); return ReadInjury(r);
}
void ReadServerHumans(std::vector<ServerHuman>& out) {
    // Called only on the thread that just completed GameServer::Update.
    // Copy POD values; no server pointers are passed to the client frame.
    if(!ServerUpdateAddress()) return;
    void* list=ServerHumans.Address(); void* head=SL_head(list);
    int guard=0;
    for(void* n=SL_next(list);n&&n!=head&&guard++<2048;n=SL_next(n)) {
        if(void* h=SL_owner(n)) {
            Human r{}; ReadCommonInjury(h,r);
            Vec3 root=E_origin(h);
            if(r.maxHealth>0 && blood::Finite(root) && std::isfinite(r.health))
                out.push_back({E_id(h),r.health,r.maxHealth,ReadInjury(r),root});
        }
    }
}
Human Read(void* h)
{
    Human r{};
    r.id=E_id(h);
    ReadCommonInjury(h,r);
    r.hidden = EC_hidden(h);
    r.origin = E_origin(h);
    r.left = E_left(h);
    r.up = E_up(h);
    r.forward = E_forward(h);
    r.scale = E_scale(h);
    return r;
}

const char* InjuryName(int injury)
{
    // compared by name, so a reordered enum in a later build can't mislabel anything
    if (injury == InjuryNone.Get()) return "unhurt";
    if (injury == InjuryLight.Get()) return "LIGHT";
    if (injury == InjuryHeavy.Get()) return "HEAVY";
    if (injury == InjuryDead.Get()) return "DEAD";
    if (injury == InjuryIncap.Get()) return "INCAP";
    return "?";
}

int Bones(void* h, const Human& info, Bone out[kMaxNodes])
{
    auto* skeleton = static_cast<char*>(EC_animMgr(h)); // the skeleton sits at offset 0 of CAnimationManager
    if (!skeleton) {
        return 0;
    }
    const int count = Sk_numNodes(skeleton);
    if (count < 1 || count > g_maxNodes) {
        return 0;
    }
    char* nodes = skeleton + Sk_nodes.Offset();
    const uintptr_t first = reinterpret_cast<uintptr_t>(nodes), stride = NodeSize.Get();
    for (int i = 0; i < count; ++i) {
        char* node = nodes + i * stride;
        const uintptr_t parent = reinterpret_cast<uintptr_t>(N_parent(node));
        out[i].name = &N_name(node);
        out[i].parent = parent >= first && parent < first + count * stride ? int((parent - first) / stride) : -1;
        const Mat34& mat=N_global(node);
        out[i].world = BoneWorld(info.left, info.up, info.forward, info.scale, info.origin, mat);
        for(int column=0;column<3;++column) {
            out[i].basis[column]=Normalized(info.left*mat.m[0][column]+info.up*mat.m[1][column]+info.forward*mat.m[2][column]);
        }
    }
    return count;
}

Damage ReadDamage(const void* d)
{
    return {D_damage(d), D_from(d), D_hit(d), D_shield(d), D_armor(d), D_crit(d)};
}

} // namespace ewbs::game
