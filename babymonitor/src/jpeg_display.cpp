#include "jpeg_display.h"

#include <esp_heap_caps.h>
#include <string.h>

#include "../../display_access.h"
#include "../../pin_config.h"

// NOTE: Include unconditionally. The Arduino IDE only adds a library to the
// build include path if it finds a plain #include during its first
// dependency-scan pass. A guard like `#if __has_include(<JPEGDEC.h>)` evaluates
// to false on that pass (library not on path yet), so the library never gets
// added — a bootstrap loop that made JPEGDEC appear "not found" even when
// installed. Install "JPEGDEC" by Larry Bank from the Library Manager.
#include <JPEGDEC.h>
#define BABYMONITOR_HAS_JPEGDEC 1

namespace {

uint16_t *frame_buffer = nullptr;
int frame_width = 0;
int frame_height = 0;
bool initialized = false;

#if BABYMONITOR_HAS_JPEGDEC
JPEGDEC jpeg_decoder;
int decode_stride = 0;

int jpeg_draw_callback(JPEGDRAW *draw) {
    if (!frame_buffer || decode_stride <= 0) {
        return 1;
    }
    if (!draw->pPixels) {
        return 1;
    }

    const uint16_t *pixels = reinterpret_cast<const uint16_t *>(draw->pPixels);
    const int src_stride = draw->iWidth;

    for (int row = 0; row < draw->iHeight; ++row) {
        const int dst_y = draw->y + row;
        if (dst_y < 0 || dst_y >= frame_height) {
            continue;
        }

        int x0 = draw->x;
        int w = draw->iWidth;
        int src_x = 0;

        if (x0 < 0) {
            src_x = -x0;
            w += x0;
            x0 = 0;
        }
        if (x0 + w > decode_stride) {
            w = decode_stride - x0;
        }
        if (w <= 0 || src_x >= src_stride) {
            continue;
        }
        if (src_x + w > src_stride) {
            w = src_stride - src_x;
        }
        if (w <= 0) {
            continue;
        }

        uint16_t *dst = frame_buffer + dst_y * decode_stride + x0;
        const uint16_t *src = pixels + row * src_stride + src_x;
        memcpy(dst, src, static_cast<size_t>(w) * sizeof(uint16_t));
    }
    return 1;
}
#endif

} // namespace

bool babymonitor_jpeg_display_init() {
    if (initialized) {
        return true;
    }
    const size_t bytes = static_cast<size_t>(LCD_WIDTH) * LCD_HEIGHT * sizeof(uint16_t);
    frame_buffer = static_cast<uint16_t *>(
        heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!frame_buffer) {
        frame_buffer = static_cast<uint16_t *>(malloc(bytes));
    }
    if (!frame_buffer) {
        Serial.println("[BabyMonitor] Failed to allocate frame buffer");
        return false;
    }
    memset(frame_buffer, 0, bytes);
    frame_width = LCD_WIDTH;
    frame_height = LCD_HEIGHT;
    initialized = true;
#if !BABYMONITOR_HAS_JPEGDEC
    Serial.println("[BabyMonitor] JPEGDEC library not found — install BitBank JPEGDEC");
#endif
    return true;
}

void babymonitor_jpeg_display_deinit() {
    if (frame_buffer) {
        free(frame_buffer);
        frame_buffer = nullptr;
    }
    initialized = false;
}

bool babymonitor_jpeg_display_frame(const uint8_t *jpeg, size_t jpeg_len, int *out_w, int *out_h) {
    if (!initialized || !jpeg || jpeg_len == 0) {
        return false;
    }

#if BABYMONITOR_HAS_JPEGDEC
    if (jpeg_decoder.openRAM(const_cast<uint8_t *>(jpeg), static_cast<int>(jpeg_len), jpeg_draw_callback) != 1) {
        return false;
    }
    // LVGL feeds draw16bitRGBBitmap with native little-endian RGB565 and the
    // bus swaps bytes internally, so match that ordering here.
    jpeg_decoder.setPixelType(RGB565_LITTLE_ENDIAN);
    const int decoded_w = jpeg_decoder.getWidth();
    const int decoded_h = jpeg_decoder.getHeight();
    decode_stride = decoded_w;
    frame_width = decoded_w;
    frame_height = decoded_h;
    if (jpeg_decoder.decode(0, 0, 0) != 1) {
        jpeg_decoder.close();
        return false;
    }
    jpeg_decoder.close();
    if (out_w) {
        *out_w = decoded_w;
    }
    if (out_h) {
        *out_h = decoded_h;
    }
    return true;
#else
    (void)jpeg_len;
    if (out_w) {
        *out_w = frame_width;
    }
    if (out_h) {
        *out_h = frame_height;
    }
    return false;
#endif
}

const uint16_t *babymonitor_jpeg_display_buffer() {
    return frame_buffer;
}

void babymonitor_jpeg_display_to_screen(int x, int y, int w, int h) {
    Arduino_CO5300 *gfx = arcane_get_display();
    if (!gfx || !frame_buffer || w <= 0 || h <= 0) {
        return;
    }
    gfx->draw16bitRGBBitmap(x, y, frame_buffer, w, h);
}
