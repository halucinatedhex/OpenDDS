// SCPI over TCP port 5025 (raw socket; telnet works: its option bytes are stripped). Up to 2 clients.
#pragma once
#include <functional>
#include <string>

using LineHandler = std::function<std::string(const std::string &line)>;   // returns the response ("" = none)

void tcp_begin(LineHandler h, std::function<void()> on_overflow);
void tcp_poll();
int tcp_clients();
