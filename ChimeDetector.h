#pragma once

#include "Chime1Detector.h"
#include "Chime2Detector.h"

enum class ChimeType { None, Chime1, Chime2 };

class ChimeDetector {
public:
	// Exactly one hop of 80 ADC samples per call.
	ChimeType process(const int16_t *block)
	{
		Spectrum spectrum;
		if (!tones.push(block, spectrum))
			return ChimeType::None;
		auto observation = filter.update(filter.classify(spectrum));
		bool first = shortPattern.update(observation);
		bool second = longPattern.update(observation);
		if (first)
			return ChimeType::Chime1;
		if (second)
			return ChimeType::Chime2;
		return ChimeType::None;
	}

	void reset()
	{
		tones.reset();
		filter = {};
		shortPattern = {};
		longPattern = {};
	}

private:
	ToneDetector tones;
	ToneFilter filter;
	Chime1Detector shortPattern;
	Chime2Detector longPattern;
};
