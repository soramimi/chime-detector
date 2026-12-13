#include "ChimeDetector.h"
#include <cstdio>

int main()
{
	ChimeDetector detector;
	int16_t block[ToneDetector::hopSize];
	unsigned ms = 0;
	while (std::fread(block, sizeof(block), 1, stdin) == 1) {
		ms += 10;
		auto match = detector.process(block);
		if (match != ChimeType::None)
			std::printf("%u %d\n", ms, int(match));
	}
	return std::ferror(stdin) ? 1 : 0;
}
