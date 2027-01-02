#include "NotificationGate.h"
#include "Chime2Detector.h"
#include <initializer_list>
#include "Chime1Detector.h"
#include "ToneFilter.h"
#include <cassert>
#include <cstring>
#include "NotificationBurst.h"

template<class Detector>
struct Replay {
	ToneFilter filter;
	Detector detector;
	int matches = 0;

	void play(Tone tone, int hops)
	{
		while (hops-- > 0)
			matches += detector.update(filter.update(tone));
	}

	void pairs(int count, int high, int low)
	{
		while (count-- > 0) {
			play(Tone::High, high);
			play(Tone::Low, low);
		}
	}
};

int main()
{
	NotificationQueue notifications;
	constexpr uint64_t start = 5000000000ULL;
	constexpr uint64_t second = 1000000;
	assert(notifications.enqueue(1, start));
	assert(notifications.enqueue(2, start + 10 * second));
	const auto reconnect = start + 60 * second;
	notifications.connected(reconnect);
	int attempts = 0, secondType = 0, heartbeats = 0;
	uint64_t now = reconnect;
	auto send = [&](const char *packet) {
		if (std::strstr(packet, "heartbeat")) {
			assert(now == reconnect + heartbeats * 30 * second);
			++heartbeats;
			return true;
		}
		if (std::strstr(packet, "chime1")) {
			assert(std::strcmp(packet, R"({"event":"chime1","timestamp":5000000000})") == 0);
			assert(now == reconnect + 10000 + attempts * second);
			return ++attempts > 2; // two local UDP failures before 10 successes
		}
		assert(std::strcmp(packet, R"({"event":"chime2","timestamp":5010000000})") == 0);
		++secondType;
		return true;
	};
	for (; now <= reconnect + 60 * second; now += 1000)
		notifications.poll(now, send);
	assert(heartbeats == 3 && attempts == 12 && secondType == 10);

	NotificationQueue expired;
	for (unsigned i = 0; i < 64; ++i)
		assert(expired.enqueue(1, start));
	assert(!expired.enqueue(2, start));
	expired.poll(start + 300 * second, [](const char *packet) {
		assert(std::strstr(packet, "heartbeat"));
		return true;
	});
	expired.poll(start + 301 * second, [](const char *) { assert(false); return false; });
	assert(expired.enqueue(2, start + 301 * second));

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

	Replay<Chime1Detector> shortTone;
	shortTone.pairs(2, 15, 15);
	shortTone.pairs(1, 15, 8);
	assert(shortTone.matches == 0);
	shortTone.play(Tone::Low, 1);
	assert(shortTone.matches == 1);
	shortTone.pairs(7, 15, 15);
	assert(shortTone.matches == 1);
	shortTone.play(Tone::Unknown, 6);
	shortTone.pairs(3, 9, 15);
	assert(shortTone.matches == 2);

	for (int high : {8, 9, 14, 22, 23}) {
		Replay<Chime1Detector> r;
		r.pairs(3, high, 14);
		assert(r.matches == (high == 14 || high == 22));
	}
	for (int gap : {3, 10}) {
		Replay<Chime1Detector> r;
		r.pairs(2, 15, 15);
		r.play(Tone::Unknown, gap);
		r.pairs(1, 15, 15);
		assert(r.matches == (gap == 3));
	}

	for (int length : {15, 30, 44, 45, 60, 75, 76, 150}) {
		Replay<Chime2Detector> r;
		r.pairs(1, length, 29);
		assert(r.matches == 0);
		r.play(Tone::Low, 1);
		r.play(Tone::Low, 200);
		assert(r.matches == (length >= 45 && length <= 75));
	}
	Replay<Chime2Detector> longTone;
	longTone.play(Tone::High, 60);
	longTone.play(Tone::Mixed, 4);
	longTone.play(Tone::Low, 30);
	assert(longTone.matches == 1);

	NotificationGate gate(3);
	using C = ChimeType;
	assert(gate.update(C::Chime1) == C::Chime1);
	assert(gate.update(C::Chime2) == C::Chime2);
	assert(gate.update(C::Chime1) == C::None);
	assert(gate.update(C::None) == C::None);
	assert(gate.update(C::Chime1) == C::None);
	assert(gate.update(C::None) == C::None);
	assert(gate.update(C::None) == C::None);
	assert(gate.update(C::Chime1) == C::Chime1);

	// Brief, unconfirmed spikes must not bridge a long interruption.
	Replay<Chime2Detector> interrupted;
	interrupted.play(Tone::High, 60);
	for (int i = 0; i < 3; ++i) {
		interrupted.play(Tone::Unknown, 3);
		interrupted.play(Tone::High, 1);
	}
	interrupted.play(Tone::Low, 30);
	assert(interrupted.matches == 0);
}
