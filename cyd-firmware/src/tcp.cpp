#include "tcp.h"
#include <WiFi.h>
#include "lineio.h"

namespace {
constexpr int MAX_CLIENTS = 2;
WiFiServer server(5025);
WiFiClient clients[MAX_CLIENTS];
LineAssembler assemblers[MAX_CLIENTS];
LineHandler handler;
std::function<void()> overflow;
}

void tcp_begin(LineHandler h, std::function<void()> on_overflow) {
	handler = std::move(h);
	overflow = std::move(on_overflow);
	server.begin();
	server.setNoDelay(true);
}

int tcp_clients() {
	int n = 0;
	for (auto &c : clients) n += c.connected() ? 1 : 0;
	return n;
}

void tcp_poll() {
	if (server.hasClient()) {
		WiFiClient nc = server.accept();
		int slot = -1;
		for (int i = 0; i < MAX_CLIENTS; i++)
			if (!clients[i].connected()) { slot = i; break; }
		if (slot < 0) {
			nc.print("-310,\"System error; too many clients\"\n");
			nc.stop();
		} else {
			clients[slot].stop();
			clients[slot] = nc;
			clients[slot].setNoDelay(true);
			assemblers[slot].reset();   // no leftover partial line from the previous client
		}
	}
	for (int i = 0; i < MAX_CLIENTS; i++) {
		WiFiClient &c = clients[i];
		if (!c.connected()) continue;
		uint8_t buf[256];
		int budget = 8;   // bounded work per loop so one client can't starve the rest
		while (budget-- > 0 && c.available()) {
			int n = c.read(buf, sizeof buf);
			if (n <= 0) break;
			bool drop = false;
			assemblers[i].feed(buf, (size_t)n, [&](const std::string &line) {
				if (drop) return;
				if (is_http_request_line(line)) {   // a web page fetch()ing the SCPI port: run none of it
					drop = true;
					return;
				}
				std::string r = handler(line);
				if (!r.empty()) {
					r += '\n';
					c.write((const uint8_t *)r.data(), r.size());
				}
			}, overflow);
			if (drop) {
				c.stop();
				assemblers[i].reset();
				break;
			}
		}
	}
}
