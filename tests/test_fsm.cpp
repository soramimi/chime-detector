#include "ToneFilter.h"
#include <cassert>

int main()
{
	ToneFilter filter;
	assert(filter.classify({2, 1, 1, .35f}) == Tone::Unknown);
	assert(filter.classify({1, 1, 1, .5f}) == Tone::Mixed);
	assert(filter.classify({1, 2, 0, .5f}) == Tone::Unknown);
	for (int i = 0; i < 2; ++i)
		assert(!filter.update(Tone::High).confirmed);
	auto high = filter.update(Tone::High);
	assert(high.edge && high.age == 3);
	assert(filter.classify({2, 1, 1, .35f}) == Tone::High);
	for (int i = 0; i < 5; ++i)
		assert(filter.update(Tone::Mixed).tone == Tone::High);
	for (int i = 0; i < 2; ++i)
		assert(!filter.update(Tone::Low).confirmed);
	auto low = filter.update(Tone::Low);
	assert(low.edge && low.previousLength == 8);
	for (int i = 0; i < 6; ++i)
		low = filter.update(Tone::Unknown);
	assert(low.tone == Tone::Unknown);
}
