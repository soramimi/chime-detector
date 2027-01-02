#pragma once

#include <cstdint>
#include <cstdio>

class NotificationBurst {
public:
	void start(unsigned type, uint64_t now)
	{
		std::snprintf(message, sizeof(message),
		              R"({"event":"chime%u","timestamp":%llu})",
		              type, static_cast<unsigned long long>(now));
		next = now;
		remaining = 10;
	}

	const char *takeDue(uint64_t now)
	{
		if (!remaining || now < next)
			return nullptr;
		--remaining;
		next = now + 1000000;
		return message;
	}

private:
	char message[64]{};
	uint64_t next = 0;
	unsigned remaining = 0;
};
