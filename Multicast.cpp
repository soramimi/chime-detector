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
NotificationQueue notifications;
uint64_t retryAfter;
bool sendPacket(const char *message);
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
	const int status = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
	const bool up = status == CYW43_LINK_UP;
	const uint64_t now = time_us_64();
	if (online != up) {
		online = up;
		cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, up);
		nextAttempt = retryAfter = 0;
		if (up)
			notifications.connected(now);
	}
	if (online) {
		notifications.poll(now, sendPacket);
		return;
	}
	// Give association and DHCP time to complete, but retry explicit failures early.
	if (now >= nextAttempt || (status < 0 && now >= retryAfter)) {
		int result = cyw43_arch_wifi_connect_async(settings.ssid, settings.password,
		                                           CYW43_AUTH_WPA2_AES_PSK);
		retryAfter = now + 3000000;
		nextAttempt = result == 0 ? now + 15000000 : retryAfter;
	}
}

void Multicast::notify(ChimeType event)
{
	if (sender && event != ChimeType::None)
		notifications.enqueue(event == ChimeType::Chime1 ? 1 : 2, time_us_64());
}

namespace {
bool sendPacket(const char *message)
{
	auto length = std::strlen(message);
	pbuf *packet = pbuf_alloc(PBUF_TRANSPORT, length, PBUF_RAM);
	if (!packet)
		return false;
	bool sent = pbuf_take(packet, message, length) == ERR_OK &&
	            udp_sendto(sender, packet, &destination, port) == ERR_OK;
	pbuf_free(packet);
	return sent;
}
}
