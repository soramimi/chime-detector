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
		if (input == Tone::Mixed || input == Tone::Unknown) {
			count = 0;
			if (++gap > 5)
				*this = {};
		} else {
			gap = 0;
			if (input != candidate) {
				candidate = input;
				count = 0;
			}
			if (count < 3)
				++count;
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
