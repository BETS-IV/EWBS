// Step 1 debug view: bones, injury state and hits drawn over the mission, and one log line per hit. Read-only.
#pragma once
#include "dk2ml.h"

namespace ewbs::overlay {

bool Resolve(const DK2ML_API* api);
void Reset();                       // a mission starts or ends
void OnHit(void* human, const void* damage, float armEdge);
void Draw(bool showHidden);

} // namespace ewbs::overlay
