#include "NotificationBurst.h"
#include "Multicast.h"
#include "pico/cyw43_arch.h"
#include "lwip/udp.h"
#include <cstring>

namespace {
// Aligned to the start of a UF2 payload. tools/configure.py fills the blank fields locally.
// Read through volatile so even LTO cannot fold the blank defaults.
struct Settings {
	char marker[16];
	char ssid[33];
	char password[64];
	uint8_t group[4];
	uint8_t port[2]; // network byte order
};
static_assert(sizeof(Settings) == 119);
alignas(256) const Settings defaults = {"CHIME-WIFI-V1", "", "", {}, {}};
Settings settings;
udp_pcb *sender;
ip_addr_t destination;
uint16_t port;
uint64_t nextAttempt;
bool online;
// NotificationGate spaces events of each type at least 10 seconds apart.
NotificationBurst bursts[2];
void sendPacket(const char *message);
}

void Multicast::init()
{
	auto source = reinterpret_cast<const volatile uint8_t *>(&defaults);
	for (size_t i = 0; i < sizeof(settings); ++i)
		reinterpret_cast<uint8_t *>(&settings)[i] = source[i];

	port = (settings.port[0] << 8) | settings.port[1];
	if (!settings.ssid[0] || settings.ssid[32] || !settings.password[0] ||
	    settings.password[63] || settings.group[0] != 239 || !port)
		return;

	if (cyw43_arch_init() != 0)
		return;
	cyw43_arch_enable_sta_mode();
	sender = udp_new();
	if (!sender) {
		cyw43_arch_deinit();
		return;
	}
	udp_set_multicast_ttl(sender, 1);
	auto group = settings.group;
	IP_ADDR4(&destination, group[0], group[1], group[2], group[3]);
}

void Multicast::poll()
{
	if (!sender)
		return;
	cyw43_arch_poll();
	bool up = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
	if (online != up) {
		online = up;
		cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, up);
		nextAttempt = 0;
	}
	uint64_t now = time_us_64();
	if (!online && now >= nextAttempt) {
		int result = cyw43_arch_wifi_connect_async(settings.ssid, settings.password,
		                                           CYW43_AUTH_WPA2_AES_PSK);
		nextAttempt = now + (result == 0 ? 30000000 : 5000000);
	}
	for (auto &burst : bursts) {
		const char *message = burst.takeDue(now);
		if (online && message)
			sendPacket(message);
	}
}

void Multicast::notify(ChimeType event)
{
	if (!sender || event == ChimeType::None)
		return;
	unsigned index = event == ChimeType::Chime1 ? 0 : 1;
	auto &burst = bursts[index];
	uint64_t now = time_us_64();
	burst.start(index + 1, now);
	const char *message = burst.takeDue(now);
	if (online)
		sendPacket(message);
}

namespace {
void sendPacket(const char *message)
{
	auto length = std::strlen(message);
	pbuf *packet = pbuf_alloc(PBUF_TRANSPORT, length, PBUF_RAM);
	if (!packet)
		return;
	if (pbuf_take(packet, message, length) == ERR_OK)
		udp_sendto(sender, packet, &destination, port);
	pbuf_free(packet);
}
}
