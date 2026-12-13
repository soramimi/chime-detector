#pragma once

#include <cstdint>

struct Spectrum {
	float highPower;
	float lowPower;
	float meanEnergy;
	float purity;
};

class ToneDetector {
public:
	static constexpr int sampleRate = 8000;
	static constexpr int windowSize = 320;

	ToneDetector();
	Spectrum analyze(const int16_t *samples) const;

private:
	float window[windowSize];
	float highCoeff;
	float lowCoeff;
};
