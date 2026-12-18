#include <stdint.h>
/* Strings in the order emitted by this component. */

const char trace_config_reset[] = "CFG rst %02X ok";

const char trace_config_saved[] = "CFG save t=%u id=%02X ok";

const char global_key[] = "sys.gcfg";

const char mode_key[] = "sys.mode";

const char trace_trigger_profile[] = "mbx F TpProf p%u";

const char trace_mode[] = "mbx F Mode p%u";

const char trace_mode_unchanged[] = "mbx F Mode noop p%u";

const char trace_mode_rejected[] = "mbx F Mode rej p%u";

const char trace_patch_commit[] = "mbx F MpPatErr commit";

const char trace_patch_result[] = "mbx F MpPatErr rc%d";

const char trace_patch_op[] = "mbx F MpPatErr op";

const char trace_grip[] = "mbx F MpGripReq %u";

const char trace_stick[] = "mbx F MpJoy %u>d%u";

const char trace_stick_request[] = "mbx F MpJoyReq %u>d%u";

const char trace_stick_target[] = "mbx F MpPatErr joy s%u t%u";

const char trace_turbo[] = "mbx F MpTurbo %u>%u %s";

const char trace_turbo_skip[] = "mbx F MpTurboSkip s%u k%d";

const char trace_turbo_request[] = "mbx F MpTurboReq %u>%u";

const char trace_turbo_target[] = "mbx F MpPatErr turbo tgt%u";

const char trace_turbo_missing[] = "mbx F MpTurboMiss s%u";

const char trace_turbo_source[] = "mbx F MpPatErr turbo src%u";

const char trace_patch_simple[] = "mbx F MpSimple %u>%u";

const char trace_patch_simple_request[] = "mbx F MpSimpleReq %u>%u";

const char trace_patch_header[] = "mbx F MpPatErr hdr sz%u";

const char trace_patch_load[] = "mbx F MpPatErr load";

const char trace_reset_config[] = "mbx F RstCfg sc=%02X";

const char trace_slot_event[] = "mbx F EvtSL p%u s%u";

const char trace_slot_failure[] = "mbx F SlotErr load";

const char trace_slot_range[] = "mbx F SlotErr range";

const char trace_slot_load[] = "mbx F Slot p%u s%u";

const char trace_read_record[] = "mbx F RdR r%u";

const char trace_load_failed[] = "mbx F MapLdFail sl%u rc%d";

const char state_off[] = "off";

const char state_on[] = "on";

const char device_id_key[] = "f5.device_id_for_ip";

const char trace_blob_dispatch[] = "mbx U BlbDS %c r%u id%u";

const char imu_key[] = "fdg_imu_cal";

const char factory_stick_key[] = "fdg_stick_cal_factory";

const char stick_key[] = "fdg_stick_cal";

const char trace_core_inject[] = "CORE inj a%02X op%02X st%02X";

const char trace_system_version[] = "mbx S Ver %04X %s";

const char firmware_build[] = "V7228 17:29:39";
