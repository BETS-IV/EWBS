#pragma once
#include "ReplayData.h"
#include "dk2ml.h"
namespace ewbs::blood::replay {
bool Init(const DK2ML_API* api);
void MapReset(); // map owns old entities; preserve separately loaded replay bytes
void LiveFrame(int now);
void RecordSpawn(int now,uint32_t id,Vec3 ground,Placement placement,float target,float seconds);
void RecordFreeze(int now,uint32_t id);
void PlaybackFrame(int now);
}
