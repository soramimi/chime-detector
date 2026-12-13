#include "NotificationGate.h"
#include "ChimeDetector.h"
#include <cstdio>

int main()
{
	ChimeDetector detector;
	NotificationGate gate;
	int16_t block[ToneDetector::hopSize];
	unsigned ms = 0;
	while (std::fread(block, sizeof(block), 1, stdin) == 1) {
		ms += 10;
		auto match = detector.process(block);
		auto event = gate.update(match);
		if (match != ChimeType::None)
			std::printf("%u %d %d\n", ms, int(match), int(event));
	}
	return std::ferror(stdin) ? 1 : 0;
}
