#pragma once

#include <cstdint>
#include <cstdio>

class NotificationQueue {
	static constexpr uint64_t second = 1000000;
	static constexpr unsigned capacity = 64; // Two types, each gated for 10 s.
	struct Burst {
		uint64_t timestamp;
		uint64_t next;
		unsigned type;
		unsigned remaining;
	};
	Burst bursts[capacity]{};
	unsigned cursor = 0;
	uint64_t nextPacket = 0;
	uint64_t nextHeartbeat = 0;

	static bool active(const Burst &burst, uint64_t now)
	{
		return burst.remaining && now - burst.timestamp < 300 * second;
	}

public:
	bool enqueue(unsigned type, uint64_t now)
	{
		for (auto &burst : bursts) {
			if (!active(burst, now)) {
				burst = {now, now, type, 10};
				return true;
			}
		}
		return false;
	}

	void connected(uint64_t now) { nextHeartbeat = now; }

	// Called only while online. Spread a backlog over multiple polls.
	template<class Send>
	void poll(uint64_t now, Send send)
	{
		if (now < nextPacket)
			return;
		char message[64];
		if (now >= nextHeartbeat) {
			std::snprintf(message, sizeof(message),
			              R"({"event":"heartbeat","timestamp":%llu})",
			              static_cast<unsigned long long>(now));
			nextHeartbeat = now + (send(message) ? 30 : 1) * second;
			nextPacket = now + 10000;
			return;
		}
		for (unsigned i = 0; i < capacity; ++i) {
			auto &burst = bursts[cursor];
			cursor = (cursor + 1) % capacity;
			if (!active(burst, now) || now < burst.next)
				continue;
			std::snprintf(message, sizeof(message),
			              R"({"event":"chime%u","timestamp":%llu})",
			              burst.type, static_cast<unsigned long long>(burst.timestamp));
			if (send(message))
				--burst.remaining;
			burst.next = now + second;
			nextPacket = now + 10000;
			return;
		}
	}
};
