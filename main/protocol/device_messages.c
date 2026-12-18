#include <stdint.h>
/* Strings in the order emitted by this component. */

const char log_key_up[] = "KEY_UP %s";

const char log_key_down[] = "KEY_DOWN %s";

const char log_keyboard_state[] = "KB base %02X%02X%02X%02X";

const char log_key_bad_length[] = "E0 ERR plen=%u";

const char log_key_off[] = "E0 DISABLE ok";

const char disable_key_event[] = "DISABLE_KEY_EVENT";

const char log_key_on[] = "E0 ENABLE ok";

const char enable_key_event[] = "ENABLE_KEY_EVENT";

const char log_diagnostic_exit[] = "mbx U FA exit";

const char log_diagnostic_enter[] = "mbx U FA enter";

const char log_third_party_timeout[] = "3P timeout";

const char log_third_party_revoke[] = "3P revoke";

const char unknown_control[] = "UNKNOWN";

const char log_motor_values[] = "M12 %u,%u,%u,%u";

const char log_motor_control[] = "MOT53 area=%u target=%02X mode=%u rc=%d";

const char log_dinput[] = "0x11 dinput=%u";

const char log_timed_motor[] = "M57 d=%u";

const char log_delta_transfer[] = "mbx U A4delta r%u %u>%u";

const char log_full_transfer[] = "mbx U A4full r%u len=%u";

const char log_switch_post[] = "mbx U A2 s%u post";

const char log_switch_skip[] = "mbx U A2 s%u skip";

const char log_slot_save[] = "mbx U A7 type=%u id=%02X post";

const char log_reset_post[] = "mbx U AF id=%02X post";

const char log_version_warning[] = "VER WARN %s %04X<min%04X";
