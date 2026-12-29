#pragma once
#include "dk2ml.h"
namespace ewbs::death {
void Init(const DK2ML_API*);
void Reset();
void Frame(bool running,bool local,bool replay,bool enabled,int chance,bool manualPressed,int now);
}
