# SoundMachine Audio Playback Fix

## Problema

El SoundMachine no reproduce los audios MP3 de la tarjeta SD. Los logs muestran que:
1. El archivo se abre correctamente
2. El decoder MP3 se inicializa
3. Se detecta el syncword y los metadatos del audio
4. Pero el archivo se cierra inmediatamente sin reproducir sonido

## Root Causes Identificados

### 1. MCLK Clock Incorrecto (CRÍTICO)
```
E (1656) ES8311: Unsupported sample rate 44100Hz with 16934400Hz MCLK
E (1656) ES8311: es8311_init(159): Clock config failed
```

El código usa `sample_rate * 384` para calcular MCLK:
- 44100 × 384 = 16934400 Hz ❌ (NO soportado por ES8311)

Según `recorder/src/es8311.c`, los combos soportados son:
- 44100 Hz → MCLK 11289600 Hz (256×)
- 48000 Hz → MCLK 12288000 Hz (256×) o 18432000 Hz (384×)

### 2. Detección Temprana de Sample Rate
```
[AudioPlayer] Detected sample rate: 48000 Hz, reconfiguring codec
...
[AudioPlayer] info: SampleRate (Hz): 44100
```

El `audio.getSampleRate()` retorna un valor inicial incorrecto (48000 Hz) antes de que el decoder haya leído el header real del MP3, causando una reconfiguración incorrecta del codec.

## Solución

### Cambio 1: Corregir cálculo de MCLK en `i2s_audio_player.cpp:35-67`

```cpp
static esp_err_t init_es8311_output(int sample_rate) {
    if (!audio_codec) {
        audio_codec = es8311_create(0, ES8311_ADDRRES_0);
        if (!audio_codec) {
            Serial.println("[AudioPlayer] es8311_create failed");
            return ESP_FAIL;
        }
    }
    // MCLK multiplier: 256x for 44100Hz family, 384x for 48000Hz family
    int mclk_mult = (sample_rate % 8000 == 0) ? 384 : 256;
    const es8311_clock_config_t clk = {
        .mclk_inverted = false,
        .sclk_inverted = false,
        .mclk_from_mclk_pin = true,
        .mclk_frequency = sample_rate * mclk_mult,
        .sample_frequency = sample_rate,
    };
    // ... resto del código igual
}
```

### Cambio 2: Mejorar detección de sample rate en `i2s_audio_player.cpp:90-123`

```cpp
extern "C" void audio_player_play_file(const char *path) {
    if (!path || !*path) return;
    if (!SD.exists(path)) {
        Serial.printf("[AudioPlayer] File not found: %s\n", path);
        return;
    }

    audio_player_stop();

    // Inicializar con sample rate por defecto 44100 Hz (más común en MP3)
    if (init_es8311_output(44100) != ESP_OK) {
        Serial.println("[AudioPlayer] ES8311 init failed before playback");
    }

    if (!audio.connecttoFS(SD, path)) {
        Serial.printf("[AudioPlayer] Failed to start decode: %s\n", path);
        return;
    }

    // Esperar a que el decoder detecte el sample rate REAL del archivo
    uint32_t wait_start = millis();
    int last_detected_rate = 0;
    while (millis() - wait_start < 1000) {
        audio.loop();
        int detected_rate = audio.getSampleRate();
        
        // Esperar un rate estable y válido por al menos 2 loops consecutivos
        if (detected_rate > 0 && detected_rate == last_detected_rate) {
            if (detected_rate != 44100) {
                Serial.printf("[AudioPlayer] Detected stable sample rate: %d Hz, reconfiguring codec\n", detected_rate);
                if (init_es8311_output(detected_rate) != ESP_OK) {
                    Serial.println("[AudioPlayer] ES8311 reconfig failed");
                }
            }
            break;
        }
        last_detected_rate = detected_rate;
        delay(10); // Pequeña pausa para evitar busy-wait
    }

    is_playing_flag = true;
    Serial.printf("[AudioPlayer] Playing (MP3): %s\n", path);
}
```

### Cambio 3: Cambiar sample rate por defecto en `i2s_audio_player.cpp:16`

```cpp
static constexpr int AUDIO_OUTPUT_SAMPLE_RATE = 44100;
```

## Archivos a Modificar

1. `/home/d3fstyle/Arduino/s3watch/arcane_watch/i2s_audio_player.cpp`
   - Línea 16: Cambiar `AUDIO_OUTPUT_SAMPLE_RATE` a 44100
   - Líneas 35-67: Agregar lógica de MCLK multiplier
   - Líneas 90-123: Mejorar wait loop para detección estable de sample rate

## Testing

Después de aplicar los cambios:
1. Compilar con `arduino-cli compile --fqbn esp32:esp32:esp32s3`
2. Subir al dispositivo
3. Probar reproducción de MP3s con diferentes sample rates (44100 Hz y 48000 Hz)
4. Verificar en serial monitor que no haya errores de ES8311 clock config
5. Confirmar que el audio se reproduce completamente sin EOF prematuro