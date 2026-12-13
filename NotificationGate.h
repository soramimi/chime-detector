#pragma once

#include "ChimeDetector.h"

// Advance once per 10 ms hop, even during silence. Each match extends
// suppression for its own kind, including matches that were suppressed.
class NotificationGate {
public:
	explicit NotificationGate(unsigned gapHops = 1000) : gap(gapHops) {}

	ChimeType update(ChimeType match)
	{
		if (first)
			--first;
		if (second)
			--second;
		if (match == ChimeType::None)
			return match;
		unsigned &remaining = match == ChimeType::Chime1 ? first : second;
		bool notify = remaining == 0;
		remaining = gap;
		return notify ? match : ChimeType::None;
	}

private:
	unsigned gap;
	unsigned first = 0;
	unsigned second = 0;
};
