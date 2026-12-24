#include "driver/i2s_std.h"
#include "driver_audio.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "driver_audio";

// Channels
static i2s_chan_handle_t tx_handle;
// static i2s_chan_handle_t rx_handle;

esp_err_t driver_audio_init(const driver_audio_config_t *config) {

    // Config Checks
    ESP_RETURN_ON_FALSE(config->dma_blocks >= 2, ESP_ERR_INVALID_ARG, TAG, "bad dma_blocks");
    ESP_RETURN_ON_FALSE(config->block_samples > 0, ESP_ERR_INVALID_ARG, TAG, "bad block_samples");

    // parse the configs
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num  = config->dma_blocks;     // blocks queued for output
    chan_cfg.dma_frame_num = config->block_samples;  // one DMA buffer = one block
    chan_cfg.auto_clear    = config->auto_clear;     // silence instead of repeats when late

    i2s_std_config_t std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(config->sample_rate_hz),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                        I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,                 // GPIO 18 later, for the ADC
            .bclk = config->pin_bclk,
            .ws   = config->pin_lrck,                // "ws" is LRCK
            .dout = config->pin_dout,
            .din  = I2S_GPIO_UNUSED,
        },
    };

    // Create the I2S channel
    // TODO: once the RX path is established, add in the rx handle
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, &tx_handle, NULL), TAG, "create channel failed");

    // Initialize TX channel
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(tx_handle, &std_cfg), TAG, "init TX failed");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(tx_handle), TAG, "enable TX failed");

    // TODO: initialize and enable the RX channel here

    ESP_LOGI(TAG, "I2S channels initialized: %d Hz, %d-sample blocks, %d DMA blocks",
        config->sample_rate_hz, config->block_samples, config->dma_blocks);
    return ESP_OK;
}