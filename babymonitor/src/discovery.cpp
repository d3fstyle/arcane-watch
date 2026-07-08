#include "discovery.h"

#include <WiFi.h>
#include <WiFiUdp.h>

namespace {

constexpr uint16_t kDiscoveryPort = 8765;
constexpr char kRequestPrefix[] = "ARCANE:BABY:REQUEST:";
constexpr char kReadyPrefix[] = "ARCANE:BABY:READY:";

WiFiUDP udp;
bool discovery_active = false;
char discovered_ip[16] = {};
uint16_t discovered_port = 8080;
uint32_t last_broadcast_ms = 0;

uint16_t parse_ready_port(const char *payload) {
    const char *colon = strrchr(payload, ':');
    if (!colon || colon == payload) {
        return 8080;
    }
    const uint16_t port = static_cast<uint16_t>(atoi(colon + 1));
    return port == 0 ? 8080 : port;
}

} // namespace

void babymonitor_discovery_start() {
    if (discovery_active) {
        return;
    }
    discovered_ip[0] = '\0';
    discovered_port = 8080;
    udp.begin(kDiscoveryPort);
    discovery_active = true;
    last_broadcast_ms = 0;
    Serial.println("[BabyMonitor] Discovery started");
}

void babymonitor_discovery_stop() {
    if (!discovery_active) {
        return;
    }
    udp.stop();
    discovery_active = false;
    Serial.println("[BabyMonitor] Discovery stopped");
}

bool babymonitor_discovery_poll_phone_ip(char *out_ip, size_t out_len, uint16_t *out_port) {
    if (!discovery_active) {
        return false;
    }

    if (discovered_ip[0] != '\0') {
        strncpy(out_ip, discovered_ip, out_len - 1);
        out_ip[out_len - 1] = '\0';
        if (out_port) {
            *out_port = discovered_port;
        }
        return true;
    }

    int packet_size = udp.parsePacket();
    while (packet_size > 0) {
        char buffer[128] = {};
        int len = udp.read(buffer, sizeof(buffer) - 1);
        if (len > 0) {
            buffer[len] = '\0';
            if (strncmp(buffer, kReadyPrefix, strlen(kReadyPrefix)) == 0) {
                const IPAddress remote = udp.remoteIP();
                strncpy(discovered_ip, remote.toString().c_str(), sizeof(discovered_ip) - 1);
                discovered_ip[sizeof(discovered_ip) - 1] = '\0';
                discovered_port = parse_ready_port(buffer + strlen(kReadyPrefix));
                Serial.printf("[BabyMonitor] Discovery reply: %s:%u\n", discovered_ip, discovered_port);
            }
        }
        packet_size = udp.parsePacket();
    }

    const uint32_t now = millis();
    if (now - last_broadcast_ms >= 2000) {
        last_broadcast_ms = now;
        IPAddress ip = WiFi.localIP();
        char message[64];
        snprintf(message, sizeof(message), "%s%s", kRequestPrefix, ip.toString().c_str());
        udp.beginPacket(IPAddress(255, 255, 255, 255), kDiscoveryPort);
        udp.write(reinterpret_cast<const uint8_t *>(message), strlen(message));
        udp.endPacket();
    }

    if (discovered_ip[0] != '\0') {
        strncpy(out_ip, discovered_ip, out_len - 1);
        out_ip[out_len - 1] = '\0';
        if (out_port) {
            *out_port = discovered_port;
        }
        return true;
    }

    return false;
}
