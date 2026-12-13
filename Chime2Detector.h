#pragma once

#include "ToneFilter.h"

class Chime2Detector {
public:
	// Residual high-tone energy can mask the start of the decaying note.
	// Only bridge mixtures after a high tone, never silence or low purity.
	bool process(const Spectrum &s)
	{
		Tone input = filter.classify(s);
		if ((state == State::LongHigh || state == State::Low) &&
		    input != Tone::Unknown && s.lowPower >= 0.4f * s.highPower)
			input = Tone::Low;

		// Require actual low dominance before firing, even if the bridge
		// has already lasted for the entire minimum low-note duration.
		if (input == Tone::Low && s.lowPower >= 1.15f * s.highPower) {
			if (dominant < 3)
				++dominant;
		} else {
			dominant = 0;
		}
		return update(filter.update(input), dominant == 3);
	}

	bool update(Observation o, bool lowDominant = true)
	{
		if (o.tone == Tone::Unknown) {
			state = State::Idle;
			return false;
		}
		if (state == State::WaitEnd || !o.confirmed)
			return false;

		if (o.edge && o.tone == Tone::High)
			state = State::LongHigh;
		if (o.edge && o.tone == Tone::Low) {
			bool valid = state == State::LongHigh &&
			             o.previousLength >= 45 && o.previousLength <= 75;
			state = valid ? State::Low : State::Idle;
		}
		if (state == State::LongHigh && o.age > 75)
			state = State::Idle;
		if (state == State::Low && o.age > 130)
			state = State::Idle;
		if (state == State::Low && o.age >= 30 && lowDominant) {
			state = State::WaitEnd;
			return true;
		}
		return false;
	}

private:
	enum class State { Idle, LongHigh, Low, WaitEnd };
	State state = State::Idle;
	ToneFilter filter;
	unsigned dominant = 0;
};
