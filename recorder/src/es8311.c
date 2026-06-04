/*
 * SPDX-FileCopyrightText: 2015-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp32-hal-i2c.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_log.h"

#include "es8311.h"
#include "es8311_reg.h"

typedef struct {
    unsigned int port;
    uint16_t dev_addr;
} es8311_dev_t;

struct coeff_div {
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

static const struct coeff_div coeff_div[] = {
    {4096000, 16000, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10},
    {12288000, 16000, 0x03, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10},
    {11289600, 44100, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10},
    {12288000, 48000, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10},
    {18432000, 48000, 0x03, 0x01, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10},
};

static const char *TAG = "ES8311";

static inline esp_err_t es8311_write_reg(es8311_handle_t dev, uint8_t reg_addr, uint8_t data) {
    es8311_dev_t *es = (es8311_dev_t *)dev;
    const uint8_t write_buf[2] = {reg_addr, data};
    return i2cWrite(es->port, es->dev_addr, write_buf, sizeof(write_buf), 1000);
}

static inline esp_err_t es8311_read_reg(es8311_handle_t dev, uint8_t reg_addr, uint8_t *reg_value) {
    es8311_dev_t *es = (es8311_dev_t *)dev;
    size_t read_count = 0;
    return i2cWriteReadNonStop(es->port, es->dev_addr, &reg_addr, 1, reg_value, 1, 1000, &read_count);
}

static int get_coeff(uint32_t mclk, uint32_t rate) {
    for (size_t i = 0; i < sizeof(coeff_div) / sizeof(coeff_div[0]); ++i) {
        if (coeff_div[i].rate == rate && coeff_div[i].mclk == mclk) {
            return (int)i;
        }
    }
    return -1;
}

esp_err_t es8311_sample_frequency_config(es8311_handle_t dev, int mclk_frequency, int sample_frequency) {
    uint8_t regv;
    int coeff = get_coeff(mclk_frequency, sample_frequency);
    if (coeff < 0) {
        ESP_LOGE(TAG, "Unsupported sample rate %dHz with %dHz MCLK", sample_frequency, mclk_frequency);
        return ESP_ERR_INVALID_ARG;
    }
    const struct coeff_div *selected_coeff = &coeff_div[coeff];

    ESP_RETURN_ON_ERROR(es8311_read_reg(dev, ES8311_CLK_MANAGER_REG02, &regv), TAG, "I2C error");
    regv &= 0x07;
    regv |= (selected_coeff->pre_div - 1) << 5;
    regv |= selected_coeff->pre_multi << 3;
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG02, regv), TAG, "I2C error");

    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG03, (selected_coeff->fs_mode << 6) | selected_coeff->adc_osr), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG04, selected_coeff->dac_osr), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG05, ((selected_coeff->adc_div - 1) << 4) | (selected_coeff->dac_div - 1)), TAG, "I2C error");

    ESP_RETURN_ON_ERROR(es8311_read_reg(dev, ES8311_CLK_MANAGER_REG06, &regv), TAG, "I2C error");
    regv &= 0xE0;
    regv |= (selected_coeff->bclk_div < 19) ? ((selected_coeff->bclk_div - 1) << 0) : (selected_coeff->bclk_div << 0);
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG06, regv), TAG, "I2C error");

    ESP_RETURN_ON_ERROR(es8311_read_reg(dev, ES8311_CLK_MANAGER_REG07, &regv), TAG, "I2C error");
    regv &= 0xC0;
    regv |= selected_coeff->lrck_h;
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG07, regv), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG08, selected_coeff->lrck_l), TAG, "I2C error");
    return ESP_OK;
}

static esp_err_t es8311_clock_config(es8311_handle_t dev, const es8311_clock_config_t *clk_cfg, es8311_resolution_t res) {
    uint8_t reg06;
    uint8_t reg01 = 0x3F;
    int mclk_hz = clk_cfg->mclk_from_mclk_pin ? clk_cfg->mclk_frequency : clk_cfg->sample_frequency * (int)res * 2;

    if (!clk_cfg->mclk_from_mclk_pin) {
        reg01 |= BIT(7);
    }
    if (clk_cfg->mclk_inverted) {
        reg01 |= BIT(6);
    }
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG01, reg01), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_read_reg(dev, ES8311_CLK_MANAGER_REG06, &reg06), TAG, "I2C error");
    if (clk_cfg->sclk_inverted) reg06 |= BIT(5); else reg06 &= ~BIT(5);
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG06, reg06), TAG, "I2C error");
    return es8311_sample_frequency_config(dev, mclk_hz, clk_cfg->sample_frequency);
}

static esp_err_t es8311_resolution_config(es8311_resolution_t res, uint8_t *reg) {
    switch (res) {
        case ES8311_RESOLUTION_16: *reg |= (3 << 2); break;
        case ES8311_RESOLUTION_18: *reg |= (2 << 2); break;
        case ES8311_RESOLUTION_20: *reg |= (1 << 2); break;
        case ES8311_RESOLUTION_24: *reg |= (0 << 2); break;
        case ES8311_RESOLUTION_32: *reg |= (4 << 2); break;
        default: return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

static esp_err_t es8311_fmt_config(es8311_handle_t dev, es8311_resolution_t res_in, es8311_resolution_t res_out) {
    uint8_t reg09 = 0;
    uint8_t reg0a = 0;
    uint8_t reg00;
    ESP_RETURN_ON_ERROR(es8311_read_reg(dev, ES8311_RESET_REG00, &reg00), TAG, "I2C error");
    reg00 &= 0xBF;
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_RESET_REG00, reg00), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_read_reg(dev, ES8311_SDPIN_REG09, &reg09), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_read_reg(dev, ES8311_SDPOUT_REG0A, &reg0a), TAG, "I2C error");
    reg09 &= (uint8_t)~(0x1C);
    reg0a &= (uint8_t)~(0x1C);
    ESP_RETURN_ON_ERROR(es8311_resolution_config(res_in, &reg09), TAG, "Resolution invalid");
    ESP_RETURN_ON_ERROR(es8311_resolution_config(res_out, &reg0a), TAG, "Resolution invalid");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_SDPIN_REG09, reg09), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_SDPOUT_REG0A, reg0a), TAG, "I2C error");
    return ESP_OK;
}

esp_err_t es8311_microphone_config(es8311_handle_t dev, bool digital_mic) {
    uint8_t reg14 = 0x1A;
    if (digital_mic) {
        reg14 |= BIT(6);
    }
    es8311_write_reg(dev, ES8311_ADC_REG17, 0xC8);
    return es8311_write_reg(dev, ES8311_SYSTEM_REG14, reg14);
}

esp_err_t es8311_init(es8311_handle_t dev, const es8311_clock_config_t *clk_cfg, es8311_resolution_t res_in, es8311_resolution_t res_out) {
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_RESET_REG00, 0x1F), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_RESET_REG00, 0x00), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_RESET_REG00, 0x80), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG01, 0x3F), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_clock_config(dev, clk_cfg, res_out), TAG, "Clock config failed");
    ESP_RETURN_ON_ERROR(es8311_fmt_config(dev, res_in, res_out), TAG, "Format config failed");
    uint8_t reg06 = 0;
    ESP_RETURN_ON_ERROR(es8311_read_reg(dev, ES8311_CLK_MANAGER_REG06, &reg06), TAG, "I2C error");
    reg06 &= (uint8_t)~BIT(5);
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_CLK_MANAGER_REG06, reg06), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_SYSTEM_REG0D, 0x01), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_SYSTEM_REG0E, 0x02), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_SYSTEM_REG12, 0x00), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_SYSTEM_REG13, 0x10), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_ADC_REG1C, 0x6A), TAG, "I2C error");
    ESP_RETURN_ON_ERROR(es8311_write_reg(dev, ES8311_DAC_REG37, 0x08), TAG, "I2C error");
    return ESP_OK;
}

esp_err_t es8311_voice_volume_set(es8311_handle_t dev, int volume, int *volume_set) {
    if (volume < 0) volume = 0;
    if (volume > 100) volume = 100;
    int reg32 = (volume == 0) ? 0 : ((volume * 256 / 100) - 1);
    if (volume_set) *volume_set = volume;
    return es8311_write_reg(dev, ES8311_DAC_REG32, reg32);
}

esp_err_t es8311_microphone_gain_set(es8311_handle_t dev, es8311_mic_gain_t gain_db) {
    return es8311_write_reg(dev, ES8311_ADC_REG16, gain_db);
}

es8311_handle_t es8311_create(unsigned int port, uint16_t dev_addr) {
    es8311_dev_t *sensor = (es8311_dev_t *)calloc(1, sizeof(es8311_dev_t));
    if (!sensor) return NULL;
    sensor->port = port;
    sensor->dev_addr = dev_addr;
    return (es8311_handle_t)sensor;
}

void es8311_delete(es8311_handle_t dev) {
    free(dev);
}
