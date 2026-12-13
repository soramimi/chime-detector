#pragma once

#include "ChimeDetector.h"

namespace Multicast {
void init();
void poll();
void notify(ChimeType event);
}
