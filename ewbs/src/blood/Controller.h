#pragma once
#include "Model.h"
#include "../compat/Game.h"
namespace ewbs::blood::controller {
void Init(const DK2ML_API* api);
void Reset();
void SetServerSampling(bool enabled);
uint64_t ServerEpoch();
void CaptureServer(uint64_t epoch);
void OnHit(void* human,const void* damage,const Settings& settings);
void Frame(const Settings& settings,int mode,bool probePressed);
}
