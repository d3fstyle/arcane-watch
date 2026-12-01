#include "es7210.h"

#include <Arduino.h>
#include <Wire.h>

static bool es7210_write_reg(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(ES7210_I2C_ADDR);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool es7210_init(void) {
    Wire.beginTransmission(ES7210_I2C_ADDR);
    if (Wire.endTransmission() != 0) {
        Serial.println("[Recorder] ES7210 not found on I2C");
        return false;
    }

    if (!es7210_write_reg(0x00, 0xFF)) {
        return false;
    }
    delay(10);
    if (!es7210_write_reg(0x00, 0x41)) {
        return false;
    }
    delay(100);

    const uint8_t init_regs[][2] = {
        {0x01, 0x00},
        {0x08, 0x00},
        {0x09, 0x13},
        {0x0A, 0x13},
        {0x10, 0x00},
        // SDP: 16-bit word, standard I2S, normal LRCK polarity (matches ESP32 16-bit STD slots).
        {0x11, 0x60},
        {0x12, 0x01},
        {0x13, 0x00},
        {0x40, 0x33},
        {0x41, 0x70},
        {0x42, 0x70},
        // bit4=select MIC, bits[3:0]=PGA. 8 = +24 dB (headroom vs max 37.5).
        {0x43, 0x18},
        {0x44, 0x18},
        {0x47, 0x08},
        {0x48, 0x08},
        // 0x00 = PGA1+PGA2 and ADC1/2 powered (0x10 would PDN_PGA1).
        {0x4B, 0x00},
        // Explicit ALC off for ADC12/ADC34.
        {0x16, 0x00},
        {0x18, 0x00},
        {0x19, 0x00},
    };

    for (size_t i = 0; i < sizeof(init_regs) / sizeof(init_regs[0]); ++i) {
        if (!es7210_write_reg(init_regs[i][0], init_regs[i][1])) {
            Serial.printf("[Recorder] ES7210 write failed reg=0x%02X\n", init_regs[i][0]);
            return false;
        }
    }

    Serial.println("[Recorder] ES7210 init OK");
    return true;
}
