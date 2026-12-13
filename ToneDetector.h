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
	static constexpr int hopSize = 80;
	bool push(const int16_t *block, Spectrum &out);
	void reset() { filled = 0; }
	Spectrum analyze(const int16_t *samples) const;

private:
	int16_t frame[windowSize];
	int filled = 0;
	float window[windowSize];
	float highCoeff;
	float lowCoeff;
};
