#include "AppDriver.hpp"
#include "driver/i2s_std.h"
#include "esp_err.h"

static i2s_chan_handle_t mic = nullptr;

void micInit()
{
    i2s_chan_config_t channel =
        I2S_CHANNEL_DEFAULT_CONFIG(
            I2S_NUM_AUTO,
            I2S_ROLE_MASTER
        );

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
}

bool micRead(int16_t *pcm)
{
    static int32_t raw[2 * kChunkSamples];
    size_t bytes = 0;

    esp_err_t err = i2s_channel_read(
        mic,
        raw,
        sizeof(raw),
        &bytes,
        1000
    );

    if (err != ESP_OK || bytes != sizeof(raw))
        return false;

    for (size_t i = 0; i < kChunkSamples; ++i)
    {
        uint32_t v =
            static_cast<uint32_t>(raw[2 * i]) >> 16;

        int32_t s = v >= 0x8000u
            ? int32_t(v) - 65536
            : int32_t(v);

        pcm[i] = static_cast<int16_t>(s);
    }

    return true;
}