#pragma once

#include "ToneFilter.h"

class Chime2Detector {
public:
	bool update(Observation o)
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
		if (state == State::Low && o.age >= 30) {
			state = State::WaitEnd;
			return true;
		}
		return false;
	}

private:
	enum class State { Idle, LongHigh, Low, WaitEnd };
	State state = State::Idle;
};
