#pragma once

#include "ToneDetector.h"

enum class Tone { Unknown, Mixed, High, Low };

// All durations count 10 ms hops. An edge is dated to the first of
// three confirming frames. Pending frames never trigger a match.
struct Observation {
	Tone tone;
	unsigned age;
	unsigned previousLength;
	bool edge;
	bool confirmed;
};

class ToneFilter {
public:
	Tone classify(const Spectrum &s) const
	{
		float threshold = stable == Tone::Unknown ? 0.40f : 0.30f;
		if (s.meanEnergy < 1e-5f || s.purity < threshold)
			return Tone::Unknown;
		if (s.highPower >= 2 * s.lowPower)
			return Tone::High;
		if (s.lowPower >= 2 * s.highPower)
			return Tone::Low;
		return Tone::Mixed;
	}

	Observation update(Tone input)
	{
		// Saturate well beyond the longest valid note.
		if (age < 1000)
			++age;
		// Count abandoned 1-2 frame candidates as part of the gap.
		// A new candidate can still complete after a full five-frame gap.
		bool pitched = input == Tone::High || input == Tone::Low;
		if (!pitched || input != candidate) {
			if (count < 3)
				gap += count;
			count = 0;
			candidate = input;
		}
		if (!pitched)
			++gap;
		if (gap > 5) {
			*this = {};
			if (pitched) {
				candidate = input;
				count = age = 1;
			}
		} else if (pitched) {
			if (count < 3)
				++count;
			if (count == 3)
				gap = 0;
			if (count == 3 && input != stable) {
				unsigned previous = age - count;
				stable = input;
				age = count;
				return {stable, age, previous, true, true};
			}
		}
		return {stable, age, 0, false, count == 3};
	}

private:
	Tone stable = Tone::Unknown;
	Tone candidate = Tone::Unknown;
	unsigned count = 0;
	unsigned age = 0;
	unsigned gap = 0;
};
