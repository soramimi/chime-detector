#include "ToneDetector.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float tau = 6.28318530718f;

struct Goertzel {
	float last = 0;
	float previous = 0;

	void push(float sample, float coeff)
	{
		float next = sample + coeff * last - previous;
		previous = last;
		last = next;
	}

	float power(float coeff) const
	{
		return std::max(0.0f, last * last + previous * previous - coeff * last * previous);
	}
};
}

ToneDetector::ToneDetector()
{
	highCoeff = 2 * std::cos(tau * 850 / sampleRate);
	lowCoeff = 2 * std::cos(tau * 661 / sampleRate);
	for (int i = 0; i < windowSize; ++i)
		window[i] = 0.5f * (1 - std::cos(tau * i / (windowSize - 1)));
}

// Input is in 12-bit ADC counts. Remove the local DC offset before windowing.
Spectrum ToneDetector::analyze(const int16_t *samples) const
{
	int sum = 0;
	for (int i = 0; i < windowSize; ++i)
		sum += samples[i];
	float mean = float(sum) / windowSize;
	Goertzel high, low;
	float energy = 0;
	for (int i = 0; i < windowSize; ++i) {
		float y = (samples[i] - mean) * window[i] / 2048.0f;
		energy += y * y;
		high.push(y, highCoeff);
		low.push(y, lowCoeff);
	}
	float h = high.power(highCoeff);
	float l = low.power(lowCoeff);
	float purity = energy > 0 ? 2 * (h + l) / (windowSize * energy) : 0;
	return {h, l, energy / windowSize, purity};
}

// Consume one 10 ms block. No zero padding at startup or after data loss.
bool ToneDetector::push(const int16_t *block, Spectrum &out)
{
	if (filled == windowSize) {
		std::copy(frame + hopSize, frame + windowSize, frame);
		filled -= hopSize;
	}
	std::copy_n(block, hopSize, frame + filled);
	filled += hopSize;
	if (filled < windowSize)
		return false;
	out = analyze(frame);
	return true;
}
