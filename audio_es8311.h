#pragma once

#include <Arduino.h>
#include <Wire.h>

#define AUDIO_ES8311_ADDR 0x18

class AudioEs8311 {
  public:
    struct CoeffDiv {
        uint32_t mclk;
        uint32_t rate;
        uint8_t pre_div;
        uint8_t pre_multi;
        uint8_t adc_div;
        uint8_t dac_div;
        uint8_t fs_mode;
        uint8_t lrck_h;
        uint8_t lrck_l;
        uint8_t bclk_div;
        uint8_t adc_osr;
        uint8_t dac_osr;
    };

    explicit AudioEs8311(TwoWire *wire = &Wire);

    bool begin(int32_t sda, int32_t scl, uint32_t frequency);
    bool setVolume(uint8_t volume);
    bool setSampleRate(uint32_t sample_rate);
    bool setBitsPerSample(uint8_t bits_per_sample);
    bool setChannels(uint8_t channels);
    bool setDacPower(bool enabled);
    bool setLdacRdac(bool enabled);
    uint32_t getCurrentSampleRate() const { return current_sample_rate_; }

  private:
    int getCoeff(uint32_t mclk, uint32_t rate) const;
    bool writeReg(uint8_t reg, uint8_t val);
    uint8_t readReg(uint8_t reg);

    TwoWire *wire_;
    uint32_t mclk_hz_ = 44100 * 256;
    uint32_t current_sample_rate_ = 44100;
};
