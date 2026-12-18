#include "errors.h"

/* Strings in the order emitted by this component. */

const char error_layer_index[] = "Error: Failed to rebuild layer index for layer %u\n";

const char error_default_index[] = "Error: Failed to rebuild default layer index";

const char error_right_stick_zones[] = "Error: Insufficient data for stick_zones_right (StickZoneList, need "
    "%zu bytes)\n";

const char error_right_stick_enable[] = "Error: Insufficient data for stick_zones_right enable flag";

const char error_left_stick_zones[] = "Error: Insufficient data for stick_zones_left (StickZoneList, need "
    "%zu bytes)\n";

const char error_left_stick_enable[] = "Error: Insufficient data for stick_zones_left enable flag";

const char error_right_trigger_zones[] = "Error: Insufficient data for trigger_zones_right zones (count=%d)\n";

const char error_right_trigger_count[] = "Error: Insufficient data for trigger_zones_right count";

const char error_right_trigger_enable[] = "Error: Insufficient data for trigger_zones_right enable flag";

const char error_left_trigger_zones[] = "Error: Insufficient data for trigger_zones_left zones (count=%d)\n";

const char error_left_trigger_count[] = "Error: Insufficient data for trigger_zones_left count";

const char error_left_trigger_enable[] = "Error: Insufficient data for trigger_zones_left enable flag";

const char error_action_short[] = "Error: Insufficient data for macro %d (action_count=%d)\n";

const char error_macro_short[] = "Error: Insufficient data for macro %d header\n";

const char error_activator_count[] = "Error: Insufficient data for activator %d (count=%d)\n";

const char error_activator_header[] = "Error: Insufficient data for activator %d header\n";

const char error_layer_header[] = "Error: Insufficient data for layer %d header\n";

const char error_layers[] = "Error: Layer count %u exceeds maximum %d\n";

const char msg_default_layer[] = "Empty default layer will be initialized (no layer data in binary).";

const char warn_no_layers[] = "Warning: Binary has 0 layers, setting to 1 (empty default layer).";

const char error_slot_header[] = "Error: Insufficient data for slot header";

const char error_no_slots[] = "Error: slot_count is 0";

const char error_policies[] = "Error: Insufficient data for runtime policies";

const char error_global_header[] = "Error: Insufficient data for global header";

const char error_parameters[] = "Error: Invalid parameters";

const char error_actions[] = "Error: Insufficient data for macro %u actions\n";

const char error_action_count[] = "Error: Macro %u has too many actions (%u > %u)\n";

const char error_macro_header[] = "Error: Insufficient data for macro %u header\n";

const char warn_activators[] = "[WARNING] activator_count (%d) exceeds "
    "MAX_ACTIVATOR_MAPPINGS_PER_LAYER (%d), truncating to %d\n";

const char error_layer_size[] = "Error: Layer %u data exceeds config size\n";

const char msg_layer_empty[] = "Initialized empty layer %u (no layer data in binary).\n";

const char error_layer_id[] = "Error: Layer ID %u exceeds maximum %u\n";

const char error_version[] = "Error: Unsupported version %d (expected %d..%d)\n";

const char error_magic[] = "Error: Invalid magic number";

const char magic_mapping[] = "XMUL";

const char error_config_short[] = "Error: Binary config too short (need at least %d bytes)\n";
