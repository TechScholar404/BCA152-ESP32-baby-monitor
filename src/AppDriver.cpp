#include "AppDriver.hpp"
#include "driver/i2s_std.h"
#include "esp_err.h"
#include "esp_log.h"

namespace {
i2s_chan_handle_t mic = nullptr;
constexpr int kSlot = 0; // Read the active left I2S channel.
constexpr int kGain = 1;
int32_t unpack(int32_t raw) {
    const auto top = static_cast<uint32_t>(raw) >> 16;
    return top >= 32768u ? int32_t(top) - 65536 : int32_t(top);
}

struct Monitor {
    unsigned frames = 0;
    unsigned active[2] = {};
    unsigned peak[2] = {};
    unsigned seconds = 0;
    void push(int32_t left, int32_t right) {
        const int32_t sample[] = {left, right};
        for (unsigned i = 0; i < 2; ++i) {
            const unsigned m = static_cast<unsigned>(sample[i] < 0 ? -sample[i] : sample[i]);
            if (m) ++active[i];
            if (m > peak[i]) peak[i] = m;
        }
        if (++frames < kSampleRate) return;
        ++seconds;
        if (seconds <= 15 || seconds % 10 == 0) {
            ESP_LOGI("MIC", "Nonzero/second L=%u R=%u | raw peaks L=%u R=%u | selected=%s",
                     active[0], active[1], peak[0], peak[1], kSlot ? "R" : "L");
        }
        frames = active[0] = active[1] = peak[0] = peak[1] = 0;
    }
};
Monitor stats;
}

void micInit() {
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    channel.dma_desc_num = 4;
    channel.dma_frame_num = 128;
    ESP_ERROR_CHECK(i2s_new_channel(&channel, nullptr, &mic));
    i2s_std_config_t cfg = {};
    cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate);
    cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
        I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    cfg.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
    cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.bclk = GPIO_NUM_26;
    cfg.gpio_cfg.ws = GPIO_NUM_25;
    cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.din = GPIO_NUM_33;
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(mic, &cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(mic));
    ESP_LOGI("DRIVER", "Microphone gain: %dx", kGain);
}

bool micRead(int16_t* pcm) {
    if (!mic || !pcm) return false;
    static int32_t raw[2 * kChunkSamples];
    size_t bytes = 0;
    const esp_err_t err = i2s_channel_read(mic, raw, sizeof(raw), &bytes, 1000);
    if (err != ESP_OK || bytes != sizeof(raw)) {
        ESP_LOGE("DRIVER", "I2S: %s; bytes=%u/%u", esp_err_to_name(err),
                 (unsigned)bytes, (unsigned)sizeof(raw));
        return false;
    }
    for (size_t i = 0; i < kChunkSamples; ++i) {
        const int32_t left = unpack(raw[2*i]);
        const int32_t right = unpack(raw[2*i+1]);
        stats.push(left, right);
        const int32_t v = (kSlot ? right : left) * kGain;
        pcm[i] = static_cast<int16_t>(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
    }
    return true;
}
