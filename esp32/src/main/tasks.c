#include "tasks.h"
#include "app_config.h"
#include "tracker.h"

esp_err_t tasks_create_links(task_links_t *links)
{
    // Create the stream buffer with room for LINK_BLOCKS blocks. Its reader should
    // wake up once there is one whole block (the "trigger level"). Sizes are in bytes
    const size_t block_bytes = AUDIO_BLOCK_SAMPLES * sizeof(float);
    links->blocks       = xStreamBufferCreate(LINK_BLOCKS * block_bytes, block_bytes);

    // Create the three queues. frames has room for LINK_FRAMES. measurements and tempo
    // have room for 1, because only the newest matters (and xQueueOverwrite needs that)

    links->frames       = xQueueCreate(LINK_FRAMES, sizeof(novelty_frame_t));
    links->measurements = xQueueCreate(1, sizeof(tracker_measurement_t));
    links->tempo        = xQueueCreate(1, sizeof(tracker_output_t));

    // Set the three counts to 0 with atomic_init
    links->dropped_blocks = 0;
    links->dropped_frames = 0;
    links->failed_writes  = 0;

    // If they are NULL, that means the chip ran out of memory and return that status
    if (links->blocks == NULL || links->frames == NULL || links->measurements == NULL || links->tempo == NULL ) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}
