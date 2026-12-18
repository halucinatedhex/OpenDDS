// Wi-Fi: joins the stored network as a station; with none stored, or no connection within 30 s, it also starts
// an open setup hotspot CYD-DDS-<last 4 hex of MAC> with a setup page on port 80. mDNS name cyd-dds.local.
#pragma once
#include <functional>
#include <string>

class WebServer;

void net_begin();
void net_poll();                       // call from loop()
std::string net_ip();
std::string net_host();
std::string net_status();              // CONNECTED <ssid> | CONNECTING <ssid> | AP <ssid> | OFF
std::string net_mac_hex();             // 12 hex digits, for *IDN?
void net_start_setup();               // bring up the setup hotspot now (Settings button)
int net_set_wifi(const std::string &ssid, const std::string &pass);   // stores and reconnects; 0 or SCPI error
WebServer &net_web();                  // the port 80 server (webui adds its routes)
void net_setup_page();                 // sends the Wi-Fi setup page for the current request
bool net_has_network();                // a station network is stored
void net_set_guard(std::function<bool()> g);   // called before /save; false = refused (it has replied)
