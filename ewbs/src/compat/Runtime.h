#pragma once
#include "Game.h"
#include "../blood/ReplayData.h"
namespace ewbs::runtime {
// Native rendering adapter: optional, only called by the explicit experimental modes.
bool Ready(const DK2ML_API* api);
void Reset();
void BeginFrame(const std::vector<void*>& humans);
bool Ground(uintptr_t human, Vec3 from, Vec3* out);
bool Spawn(uint32_t effect, bool pool, bool directional, Vec3 ground, Vec3 direction, float scale,bool custom=false,int footprint=0,blood::replay::Placement* placed=nullptr);
bool Grow(uint32_t effect,float scale);
void StartAnimation(uint32_t effect,int now,float maximum,float seconds);
void StopAnimation(uint32_t effect);
void Animate(int now);
bool RemoveProbe(uint32_t effect);
bool SpawnRecorded(uint32_t effect,uint32_t art,Vec3 ground,float yaw,float scale);
bool HasEffect(uint32_t effect);
bool DeletingEffect(uint32_t effect);
void RemoveAllEffects();
}
