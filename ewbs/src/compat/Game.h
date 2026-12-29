// The only file pair that knows game names. Everything is resolved by name from the PDB (rules R2, R4).
// Read-only: nothing here writes game memory. Main thread only.
#pragma once
#include <cstdint>

#include "../core/Math.h"
#include "../blood/Model.h"
#include "dk2ml.h"

namespace ewbs::game {

constexpr int kMaxNodes = 64;

bool Resolve(const DK2ML_API* api); // names + layout sanity check
void* TakeDamageAddress();
void* MoveSpeedAddress();
void* ServerUpdateAddress();
struct ServerHuman {
    uint32_t id; float health; int maxHealth; blood::Injury injury; Vec3 root;
};
void ReadServerHumans(std::vector<ServerHuman>& out);
bool LocalSinglePlayer(); // main thread; false if unavailable or cooperative
blood::Injury CommonInjury(const void* human); // common base fields only, safe for Human_Server

struct Camera { Mat44 view, proj; int viewport[4]; };
bool GetCamera(Camera* out);
int TimeMs();

// Calls fn(human, user) for every client human.
void ForEachHuman(void (*fn)(void*, void*), void* user);

struct Human {
    uint32_t id;
    float health;
    int maxHealth;   // from the entity template; 0 = unknown
    int injury;      // eHumanInjuryType, -1 = unknown
    bool hidden;     // hidden in fog of war
    Vec3 origin, left, up, forward;
    float scale;
};
Human Read(void* human);
const char* InjuryName(int injury);
blood::Injury ReadInjury(const Human& h);
void* Client();

struct Bone { const char* name; int parent; Vec3 world; Vec3 basis[3]; };
int Bones(void* human, const Human& info, Bone out[kMaxNodes]); // 0 = no usable skeleton

struct Damage {
    float amount;
    Vec3 from, hit;
    bool shield, armor, crit;
};
Damage ReadDamage(const void* damage);

} // namespace ewbs::game
