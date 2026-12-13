#pragma once

#include "ToneFilter.h"

class Chime1Detector {
public:
	bool update(Observation o)
	{
		if (o.tone == Tone::Unknown) {
			state = State::Idle;
			return false;
		}
		if (state == State::WaitEnd || !o.confirmed)
			return false;

		if (o.edge && o.tone == Tone::High) {
			unsigned period = highLength + o.previousLength;
			if (state == State::Low && valid(o.previousLength) &&
			    period >= 24 && period <= 36)
				++pairs;
			else
				pairs = 0;
			state = State::High;
		} else if (o.edge && o.tone == Tone::Low) {
			highLength = o.previousLength;
			state = state == State::High && valid(highLength) ? State::Low : State::Idle;
		}

		if (o.age > 22)
			state = State::Idle;
		if (state == State::Low && pairs == 2 && o.age >= 9) {
			state = State::WaitEnd;
			return true;
		}
		return false;
	}

private:
	enum class State { Idle, High, Low, WaitEnd };
	State state = State::Idle;
	unsigned highLength = 0;
	unsigned pairs = 0;

	static bool valid(unsigned hops) { return hops >= 9 && hops <= 22; }
};
