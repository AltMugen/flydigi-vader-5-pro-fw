#include "display/dynamic_lighting.h"
#ifdef F5_DYNAMIC_LIGHTING
#include "display/board_output.h"
#include "display/indication.h"
#include "display/link.h"
#include "system/dynamic_lighting.h"
#include "system/status.h"

void dynamic_lighting_update(const Inputs *inputs, uint32_t elapsed_ms)
{
    if (!dynamic_lighting_enabled() || !inputs)
        return;
    OutputMode output = board_output_mode();
    if (!indication_profile_lighting_active() || output == OUTPUT_OFF ||
        output == OUTPUT_SHUTDOWN) {
        dynamic_lighting_invalidate();
        return;
    }

    LightingInput sample = {
        .imu_valid = inputs->controls.imu_valid != 0,
        .charging = device_status()->charging,
        .battery_mv = inputs->battery.mv,
        .battery_valid = inputs->battery.valid != 0,
        .buttons = inputs->controls.buttons.mask,
        .lt = inputs->controls.lt,
        .rt = inputs->controls.rt,
    };
    for (unsigned i = 0; i < 3; ++i)
        sample.accel[i] = inputs->controls.accel[i];
    LightTransfer transfer;
    LightTransferKind kind =
        dynamic_lighting_prepare(&sample, elapsed_ms, display_upload_pending(), &transfer);
    bool accepted;
    switch (kind) {
        case LIGHT_TRANSFER_RGB: {
            /* SI command 0x33 consumes GRB. 0x31 animation uses RGB. */
            uint8_t grb[sizeof(LightingFrame)];
            for (unsigned i = 0; i < LIGHTING_LED_COUNT; ++i) {
                grb[3 * i] = transfer.frame.leds[i].green;
                grb[3 * i + 1] = transfer.frame.leds[i].red;
                grb[3 * i + 2] = transfer.frame.leds[i].blue;
            }
            accepted = send_colors(grb, sizeof grb);
            break;
        }
        case LIGHT_TRANSFER_ANIMATION:
            accepted = send_animation(transfer.animation, sizeof *transfer.animation);
            break;
        default:
            return;
    }
    dynamic_lighting_complete(kind, &transfer, accepted);
}
#else
typedef int display_dynamic_lighting_disabled_translation_unit;
#endif
