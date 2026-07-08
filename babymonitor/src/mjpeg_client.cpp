#include "mjpeg_client.h"

#include <WiFiClient.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace {

TaskHandle_t mjpeg_task = nullptr;
volatile bool mjpeg_running = false;
char mjpeg_host[16] = {};
uint16_t mjpeg_port = 8080;
char mjpeg_path[32] = "/video";
babymonitor_frame_cb_t frame_cb = nullptr;
void *frame_user = nullptr;

bool read_line(WiFiClient &client, char *line, size_t line_len) {
    size_t idx = 0;
    while (client.connected() && idx + 1 < line_len) {
        if (!client.available()) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        const char c = static_cast<char>(client.read());
        if (c == '\n') {
            line[idx] = '\0';
            return true;
        }
        if (c != '\r') {
            line[idx++] = c;
        }
    }
    line[idx] = '\0';
    return idx > 0;
}

bool read_exact(WiFiClient &client, uint8_t *buffer, size_t len) {
    size_t received = 0;
    while (received < len) {
        if (!client.connected()) {
            return false;
        }
        const int chunk = client.read(buffer + received, len - received);
        if (chunk <= 0) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        received += static_cast<size_t>(chunk);
    }
    return true;
}

void mjpeg_task_fn(void *param) {
    (void)param;
    WiFiClient client;
    uint8_t *jpeg_buffer = static_cast<uint8_t *>(malloc(65536));
    if (!jpeg_buffer) {
        mjpeg_running = false;
        vTaskDelete(nullptr);
        return;
    }

    while (mjpeg_running) {
        if (!client.connect(mjpeg_host, mjpeg_port)) {
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }

        client.print(String("GET ") + mjpeg_path + " HTTP/1.1\r\nHost: " + mjpeg_host + "\r\nConnection: close\r\n\r\n");

        char line[128];
        if (!read_line(client, line, sizeof(line))) {
            client.stop();
            vTaskDelay(pdMS_TO_TICKS(300));
            continue;
        }

        while (read_line(client, line, sizeof(line))) {
            if (line[0] == '\0') {
                break;
            }
        }

        while (mjpeg_running && client.connected()) {
            if (!read_line(client, line, sizeof(line))) {
                break;
            }
            if (strncmp(line, "--", 2) != 0 && line[0] != '\0') {
                continue;
            }

            size_t content_length = 0;
            while (read_line(client, line, sizeof(line))) {
                if (line[0] == '\0') {
                    break;
                }
                if (strncasecmp(line, "Content-Length:", 15) == 0) {
                    content_length = static_cast<size_t>(atoi(line + 15));
                }
            }

            if (content_length == 0 || content_length > 65536) {
                continue;
            }
            if (!read_exact(client, jpeg_buffer, content_length)) {
                break;
            }

            if (frame_cb) {
                frame_cb(jpeg_buffer, content_length, frame_user);
            }
        }

        client.stop();
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    free(jpeg_buffer);
    mjpeg_task = nullptr;
    vTaskDelete(nullptr);
}

} // namespace

bool babymonitor_mjpeg_client_start(const char *host, uint16_t port, const char *path, babymonitor_frame_cb_t cb, void *user) {
    if (!host || !path) {
        return false;
    }
    babymonitor_mjpeg_client_stop();
    strncpy(mjpeg_host, host, sizeof(mjpeg_host) - 1);
    mjpeg_host[sizeof(mjpeg_host) - 1] = '\0';
    mjpeg_port = port;
    strncpy(mjpeg_path, path, sizeof(mjpeg_path) - 1);
    mjpeg_path[sizeof(mjpeg_path) - 1] = '\0';
    frame_cb = cb;
    frame_user = user;
    mjpeg_running = true;
    xTaskCreatePinnedToCore(mjpeg_task_fn, "babymonitor_mjpeg", 8192, nullptr, 2, &mjpeg_task, 0);
    return true;
}

void babymonitor_mjpeg_client_stop() {
    mjpeg_running = false;
    for (int i = 0; i < 50 && mjpeg_task != nullptr; ++i) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    mjpeg_task = nullptr;
}

bool babymonitor_mjpeg_client_running() {
    return mjpeg_running;
}
