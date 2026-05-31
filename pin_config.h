#pragma once

#define XPOWERS_CHIP_AXP2101

#define LCD_SDIO0 4
#define LCD_SDIO1 5
#define LCD_SDIO2 6
#define LCD_SDIO3 7
#define LCD_SCLK 11
#define LCD_CS 12
#define LCD_RESET 8
#define LCD_WIDTH 410
#define LCD_HEIGHT 502

#define IIC_SDA 15
#define IIC_SCL 14
#define TP_INT 38
#define TP_RESET 9
#define WAKE_BUTTON_GPIO 0
#define RESET_BUTTON_GPIO 10  // Physical button — single click triggers esp_restart()
#define IMU_INT_GPIO 21

const int SDMMC_CLK = 2;
const int SDMMC_CMD = 1;
const int SDMMC_DATA = 3;
const int SDMMC_CS = 17;

// Audio codec (ES8311 DAC / ES7210 ADC)
#define I2S_MCLK_PIN 16
#define I2S_SCLK_PIN 41
#define I2S_LRCK_PIN 45
#define I2S_DSDIN_PIN 40   // ADC data in (ES7210 -> ESP32)
#define I2S_ASDOUT_PIN 42  // DAC data out (ESP32 -> ES8311)
#define PA_CTRL_PIN 46     // Power amplifier control
