#include <stdint.h>
/* Strings in the order emitted by this component. */

const char trace_mode_factory[] = "mbx L Factory kind%u dry%u";

const char trace_trigger_type[] = "0x35 TrigType l%u r%u dry%u";

const char trace_trigger_bad_type[] = "0x35 ERR type l%u r%u";

const char trace_trigger_length[] = "0x35 ERR plen%u";

const char trace_vibration_level[] = "0x34 Vib L%u→%u s%u";

const char trace_vibration_length[] = "0x34 ERR plen=0";

const char trace_sleep[] = "mbx L Sleep %u";

const char trace_config_slot[] = "mbx L Cfg s%u a%u";

const char trace_mode_raw[] = "mbx L Mode raw%02X p%u";

const char trace_mode_invalid[] = "mbx L Mode raw%02X bad";

const char trace_pair_active[] = "mbx L Mode raw00 pair dry0";

const char trace_pair_dry[] = "mbx L Mode raw00 pair dry1";

const char trace_mode_length[] = "mbx L Mode bad plen%u";

const char trace_dry_run[] = "mbx L DryRun %u";
