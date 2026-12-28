#pragma once
#include <SendQueue.h>

// Wi-Fi and MQTT link to the server. Never blocks for long, so the pulse
// sensor keeps running while the network is down.
namespace network {
void begin();
void loop();
void enqueue(Record record);
int rssi();  // dBm, 0 when offline
bool online();
std::size_t queued();
}  // namespace network