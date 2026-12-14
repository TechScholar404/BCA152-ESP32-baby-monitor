#include "AppDriver.hpp"
#include "driver/i2s_std.h"
#include "esp_err.h"
#include "esp_log.h"

namespace {

constexpr const char* TAG = "DRIVER";

// Experimental microphone gain.
// Set to 1 to restore original sensitivity.
constexpr int32_t MIC_GAIN = 2;

static i2s_chan_handle_t mic = nullptr;

} // namespace

void micInit()
{
    i2s_chan_config_t channel =
        I2S_CHANNEL_DEFAULT_CONFIG(
            I2S_NUM_AUTO,
            I2S_ROLE_MASTER
        );

    channel.dma_desc_num = 4;
    channel.dma_frame_num = 128;

    ESP_ERROR_CHECK(
        i2s_new_channel(&channel, nullptr, &mic)
    );

    i2s_std_config_t cfg = {};

    cfg.clk_cfg =
        I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate);

    cfg.slot_cfg =
        I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_STEREO
        );

    cfg.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;

    cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.bclk = GPIO_NUM_26;
    cfg.gpio_cfg.ws   = GPIO_NUM_25;
    cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.din  = GPIO_NUM_33;

    ESP_ERROR_CHECK(
        i2s_channel_init_std_mode(mic, &cfg)
    );

    ESP_ERROR_CHECK(
        i2s_channel_enable(mic)
    );

    ESP_LOGI(
        TAG,
        "Microphone gain: %dx",
        static_cast<int>(MIC_GAIN)
    );
}

bool micRead(int16_t* pcm)
{
    if (pcm == nullptr || mic == nullptr) {
        ESP_LOGE(TAG, "Invalid microphone state");
        return false;
    }

    static int32_t raw[2 * kChunkSamples];

    size_t bytes = 0;

    esp_err_t err = i2s_channel_read(
        mic,
        raw,
        sizeof(raw),
        &bytes,
        1000
    );

    if (err != ESP_OK) {
        ESP_LOGE(
            TAG,
            "I2S read failed: %s",
            esp_err_to_name(err)
        );

        return false;
    }

    if (bytes != sizeof(raw)) {
        ESP_LOGW(
            TAG,
            "Incomplete audio: %u/%u bytes",
            static_cast<unsigned>(bytes),
            static_cast<unsigned>(sizeof(raw))
        );

        return false;
    }

    for (size_t i = 0; i < kChunkSamples; ++i)
    {
        // Read left channel (L/R connected to GND).
        const uint32_t value =
            static_cast<uint32_t>(raw[2 * i]) >> 16;

        // Convert to signed PCM.
        int32_t sample =
            value >= 0x8000u
                ? static_cast<int32_t>(value) - 65536
                : static_cast<int32_t>(value);

        // Apply digital amplification.
        sample *= MIC_GAIN;

        // Prevent integer wraparound.
        if (sample > 32767) {
            sample = 32767;
        } else if (sample < -32768) {
            sample = -32768;
        }

        pcm[i] = static_cast<int16_t>(sample);
    }

    return true;
}