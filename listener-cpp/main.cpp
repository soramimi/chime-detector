#include <arpa/inet.h>
#include <getopt.h>
#include <json-c/json.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <string_view>

namespace {
volatile std::sig_atomic_t stopped = 0;

void stop(int)
{
	stopped = 1;
}

int error(const char *operation)
{
	std::perror(operation);
	return 1;
}

void logEvent(std::string_view name)
{
	const std::time_t now = std::time(nullptr);
	std::tm local{};
	if (!localtime_r(&now, &local)) {
		std::perror("localtime_r");
		return;
	}

	constexpr auto path = "/tmp/chime-detector.log";
	std::ofstream log(path, std::ios::app);
	log << std::put_time(&local, "[%Y-%m-%d,%H:%M:%S]") << " detected '" << name << "'\n";
	log.close();
	if (!log)
		std::fprintf(stderr, "Failed to append to %s\n", path);
}

void printEvent(json_tokener *parser, const char *data, int length, in_addr peer)
{
	json_tokener_reset(parser);
	json_object *message = json_tokener_parse_ex(parser, data, length);
	if (!message)
		return;

	json_object *event = nullptr, *timestamp = nullptr;
	if (json_object_is_type(message, json_type_object) &&
	    (json_object_object_length(message) == 1 ||
	     (json_object_object_length(message) == 2 &&
	      json_object_object_get_ex(message, "timestamp", &timestamp) &&
	      json_object_is_type(timestamp, json_type_int) &&
	      json_object_get_int64(timestamp) >= 0)) &&
	    json_object_object_get_ex(message, "event", &event) &&
	    json_object_is_type(event, json_type_string)) {
		std::string_view name(json_object_get_string(event), json_object_get_string_len(event));
		if (name == "chime1" || name == "chime2") {
			logEvent(name);
			char address[INET_ADDRSTRLEN];
			if (inet_ntop(AF_INET, &peer, address, sizeof(address))) {
				std::printf("%s %s\n", address, name.data());
				std::fflush(stdout);
			}
		}
	}
	json_object_put(message);
}

int receiveEvents(int fd, const char *group, unsigned short port, const char *interface)
{
	ip_mreq membership{};
	if (inet_pton(AF_INET, group, &membership.imr_multiaddr) != 1 ||
	    inet_pton(AF_INET, interface, &membership.imr_interface) != 1) {
		std::fprintf(stderr, "Expected IPv4 addresses for --group and --interface\n");
		return 2;
	}

	int reuse = 1;
	if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0)
		return error("SO_REUSEADDR");
	sockaddr_in local{};
	local.sin_family = AF_INET;
	local.sin_port = htons(port);
	local.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(fd, reinterpret_cast<sockaddr *>(&local), sizeof(local)) < 0)
		return error("bind");
	if (setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &membership, sizeof(membership)) < 0)
		return error("IP_ADD_MEMBERSHIP");

	json_tokener *parser = json_tokener_new();
	if (!parser)
		return error("json_tokener_new");
	json_tokener_set_flags(parser, JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
	std::printf("Listening on %s:%u\n", group, unsigned(port));
	std::fflush(stdout);

	int result = 0;
	while (!stopped) {
		char data[1024];
		sockaddr_in peer{};
		socklen_t size = sizeof(peer);
		ssize_t length = recvfrom(fd, data, sizeof(data), 0,
		                          reinterpret_cast<sockaddr *>(&peer), &size);
		if (length < 0) {
			if (errno == EINTR)
				continue;
			result = error("recvfrom");
			break;
		}
		if (std::string_view(data, length).find('\0') == std::string_view::npos)
			printEvent(parser, data, static_cast<int>(length), peer.sin_addr);
	}
	json_tokener_free(parser);
	return result;
}
}

int main(int argc, char **argv)
{
	const char *group = "239.255.42.99";
	const char *interface = "0.0.0.0";
	unsigned short port = 5000;
	const option options[] = {
		{"group", required_argument, nullptr, 'g'},
		{"port", required_argument, nullptr, 'p'},
		{"interface", required_argument, nullptr, 'i'},
		{"help", no_argument, nullptr, 'h'},
		{}
	};
	int arg;
	while ((arg = getopt_long(argc, argv, "h", options, nullptr)) != -1) {
		switch (arg) {
		case 'g':
			group = optarg;
			break;
		case 'i':
			interface = optarg;
			break;
		case 'p': {
			const char *end = optarg + std::string_view(optarg).size();
			auto parsed = std::from_chars(optarg, end, port);
			if (parsed.ec != std::errc{} || parsed.ptr != end || port == 0) {
				std::fprintf(stderr, "Expected --port in range 1-65535\n");
				return 2;
			}
			break;
		}
		case 'h':
			std::printf("Usage: %s [--group 239.255.42.99] [--port 5000] [--interface 0.0.0.0]\n", argv[0]);
			return 0;
		default:
			return 2;
		}
	}
	if (optind != argc) {
		std::fprintf(stderr, "Unexpected argument: %s\n", argv[optind]);
		return 2;
	}

	struct sigaction action{};
	action.sa_handler = stop;
	sigemptyset(&action.sa_mask);
	if (sigaction(SIGINT, &action, nullptr) < 0)
		return error("sigaction");
	int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (fd < 0)
		return error("socket");
	int result = receiveEvents(fd, group, port, interface);
	close(fd);
	return result;
}
