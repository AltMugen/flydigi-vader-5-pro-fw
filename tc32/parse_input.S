/* TC32 reconstruction of parse_input in input.c (RF 1.0.4.8).
 * Local branches use labels. Calls and RAM references are resolved at link time. */
#include "../tc32_constants.h"

    .section  .text.parse_input,"ax",%progbits
    .code     16
    .align    2
    .global   parse_input
    .thumb_func
    .type     parse_input, %function
parse_input:
    tpush     {r4, r5, r6, r7, lr}
    tsub      sp, #36
    tloadr    r4, .Laddr_uart_in
    tloadrb   r3, [r4, #4]
    tmov      r5, #0
    tcmp      r3, #90
    tjeq      .Lcheck_header

.Lreturn:
    tadd      r0, r5, #0
    tadd      sp, sp, #36
    tpop      {r4, r5, r6, r7, pc}

.Lcheck_header:
    tloadrb   r3, [r4, #5]
    tcmp      r3, #165
    tjne      .Lreturn
    tloadr    r3, [r4, #0]
    tcmp      r3, #32
    tjne      .Lreturn
    tadd      r0, r4, #6
    tmov      r1, #29
    tjl       byte_sum
    tmov      r3, #35
    tloadrb   r3, [r4, r3]
    tcmp      r3, r0
    tjne      .Lreturn
    tadd      r5, r4, #4
    tloadr    r0, .Laddr_last_uart
    tadd      r1, r5, #0
    tmov      r2, #32
    tjl       memcpy
    tloadr    r4, .Laddr_report_buffer
    tadd      r6, r4, #1
    tadd      r0, r6, #0
    tadd      r1, r5, #0
    tmov      r2, #32
    tjl       memcpy
    tloadrb   r3, [r4, #3]
    tcmp      r3, #239
    tjeq      .Lsend_ef
    tcmp      r3, #238
    tjeq      .Lextended
    tloadr    r3, .Laddr_desktop_active
    tloadrb   r3, [r3, #0]
    tcmp      r3, #1
    tjeq      .Lusb_other
    tloadr    r3, .Laddr_config
    tloadrb   r3, [r3, #10]
    tcmp      r3, #1
    tjeq      .Lqueue_other

.Lconsumed:
    tadd      r0, r4, #1
    tmov      r1, #0
    tmov      r2, #32
    tjl       memset
    tmov      r5, #1
    tj        .Lreturn

.Lextended:
    tloadrb   r3, [r4, #4]
    tcmp      r3, #1
    tjeq      .Lshort_report
    tcmp      r3, #4
    tjeq      .Lclear_link
    tcmp      r3, #16
    tjeq      .Lfull_input
    tcmp      r3, #32
    tjne      .Lcheck_config
    tj        .Lanalog

.Lcheck_config:
    tcmp      r3, #6
    tjne      .Lconsumed
    tloadr    r3, .Laddr_desktop_active
    tloadrb   r3, [r3, #0]
    tcmp      r3, #1
    tjne      .Lqueue_config
    tj        .Lset_filter

.Lqueue_config:
    tloadr    r3, .Laddr_config
    tloadrb   r3, [r3, #10]
    tcmp      r3, #1
    tjne      .Lconsumed
    tadd      r1, r4, #1
    tloadr    r0, .Laddr_command_queue
    tmov      r2, #32
    tjl       queue_command
    tj        .Lconsumed

.Lsend_ef:
    tadd      r0, r6, #0
    tjl       stage_ef
    tloadr    r3, .Laddr_desktop_active
    tloadrb   r3, [r3, #0]
    tcmp      r3, #1
    tjne      .Lconsumed
    tjl       forward_ef
    tj        .Lconsumed

.Lusb_other:
    tadd      r5, sp, #4
    tadd      r0, r5, #0
    tadd      r1, r6, #0
    tmov      r2, #32
    tjl       memcpy
    tadd      r0, r5, #0
    tmov      r1, #32
    tjl       send_other
    tj        .Lconsumed

.Lqueue_other:
    tloadr    r0, .Laddr_command_queue
    tadd      r1, r6, #0
    tmov      r2, #32
    tjl       queue_command
    tj        .Lconsumed

.Lshort_report:
    tloadr    r3, .Laddr_desktop_active
    tloadrb   r3, [r3, #0]
    tcmp      r3, #1
    tjeq      .Lsend_short
    tadd      r0, r4, #5
    tjl       stage20
    tj        .Lconsumed

.Lclear_link:
    tloadr    r3, .Laddr_config
    tloadrb   r2, [r3, #10]
    tcmp      r2, #1
    tjne      .Lconsumed
    tstorerb  r2, [r3, #11]
    tj        .Lconsumed

.Lfull_input:
    tadd      r5, r4, #4
    tloadrb   r0, [r5, #1]
    tstorer   r0, [sp, #0]
    tloadr    r3, .Laddr_desktop_active
    tloadrb   r3, [r3, #0]
    tcmp      r3, #1
    tjne      .Lqueue_extended
    tshftl    r0, r0, #31
    tjmi      .Lbuild_xinput

.Ldesktop:
    tloadrb   r2, [r4, #31]
    tmov      r0, #30
    tloadr    r3, [sp, #0]
    tand      r0, r3
    tjeq      .Ldesktop_idle
    tloadr    r3, .Lpool_system_tick_addr
    tloadr    r1, [r3, #0]
    tloadr    r3, .Laddr_last_desktop_tick
    tstorer   r1, [r3, #0]
    tloadr    r7, .Laddr_held
    tadd      r1, r5, #0
    tadd      r3, r7, #0
    tjl       merge_desktop
    tloadr    r6, .Laddr_desktop_data
    tadd      r0, r7, #0
    tloadr    r1, .Laddr_last_sent
    tadd      r2, r6, #0
    tloadr    r3, .Laddr_desktop_pending
    tjl       stage_desktop
    tloadrb   r3, [r5, #4]
    tloadrb   r1, [r5, #5]
    tshftl    r1, r1, #8
    tor       r1, r3
    tshftl    r1, r1, #16
    tloadr    r0, [sp, #0]
    tshftl    r0, r0, #30
    tjpl      .Lconsumed
    tshftr    r1, r1, #24
    tloadrb   r3, [r5, #17]
    tloadrb   r2, [r5, #18]
    tshftl    r2, r2, #8
    tadd      r0, r2, #0
    tor       r0, r3
    tjne      .Lschedule_keys
    tcmp      r1, #0
    tjne      .Lschedule_keys
    tloadrb   r3, [r5, #19]
    tloadrb   r2, [r5, #20]
    tshftl    r5, r2, #8
    tor       r5, r3
    tjeq      .Lconsumed

.Lstore_mouse:
    tshftl    r0, r0, #8
    tstorer   r0, [sp, #0]
    tloadr    r5, [r6, #16]
    tloadr    r0, .Lpool_outer_byte_mask
    tand      r0, r5
    tloadr    r5, [sp, #0]
    tor       r0, r5
    tstorer   r0, [r6, #16]
    tshftl    r2, r2, #8
    tor       r3, r2
    tstorerb  r3, [r6, #19]
    tshftr    r3, r3, #8
    tstorerb  r3, [r6, #20]
    tloadr    r3, .Laddr_wheel
    tstorerb  r1, [r3, #0]
    tloadrb   r3, [r7, #0]
    tstorerb  r3, [r6, #16]
    tloadr    r0, .Laddr_desktop_pending
    tloadrb   r2, [r0, #0]
    tmov      r3, #2
    tor       r3, r2
    tstorerb  r3, [r0, #0]
    tj        .Lconsumed

.Lanalog:
    tloadrb   r3, [r4, #5]
    tcmp      r3, #0
    tjne      .Lanalog_on
    tmov      r0, #0
    tjl       set_analog_flag
    tj        .Lconsumed

.Lqueue_extended:
    tadd      r0, r4, #1
    tjl       stage_ee
    tj        .Lconsumed

.Lsend_short:
    tadd      r5, r4, #5
    tadd      r0, r4, #0
    tadd      r0, r0, #11
    tloadr    r3, .Laddr_mode_word
    tloadrb   r1, [r3, #0]
    tjl       filter_axes
    tadd      r0, r5, #0
    tmov      r1, #20
    tjl       usb_ep1
    tj        .Lconsumed

.Lanalog_on:
    tmov      r0, #1
    tjl       set_analog_flag
    tj        .Lconsumed

.Ldesktop_idle:
    tloadr    r5, .Laddr_held
    tadd      r0, r5, #0
    tjl       desktop_empty
    tcmp      r0, #0
    tjeq      .Lclear_desktop
    tj        .Lconsumed

.Lclear_desktop:
    tadd      r0, r5, #0
    tjl       clear_desktop
    tadd      r0, r5, #0
    tloadr    r1, .Laddr_last_sent
    tloadr    r2, .Laddr_desktop_data
    tloadr    r3, .Laddr_desktop_pending
    tjl       stage_desktop
    tj        .Lconsumed

.Lschedule_keys:
    tloadrb   r3, [r5, #19]
    tloadrb   r2, [r5, #20]
    tj        .Lstore_mouse

.Lset_filter:
    tloadrb   r2, [r4, #5]
    tloadr    r3, .Laddr_mode_word
    tstorerb  r2, [r3, #0]
    tj        .Lconsumed

.Lbuild_xinput:
    tadd      r6, sp, #4
    tadd      r0, r6, #0
    tmov      r1, #0
    tmov      r2, #20
    tjl       memset
    tmov      r3, #20
    tstorerb  r3, [r6, #1]
    tloadrb   r2, [r5, #2]
    tloadrb   r3, [r5, #3]
    tshftl    r3, r3, #8
    tor       r3, r2
    tstorerb  r3, [r6, #2]
    tshftr    r3, r3, #8
    tstorerb  r3, [r6, #3]
    tloadrb   r3, [r5, #6]
    tstorerb  r3, [r6, #4]
    tloadrb   r3, [r5, #7]
    tstorerb  r3, [r6, #5]
    tloadrb   r2, [r5, #8]
    tloadrb   r3, [r5, #9]
    tshftl    r3, r3, #8
    tor       r3, r2
    tstorerh  r3, [r6, #6]
    tloadrb   r2, [r5, #10]
    tloadrb   r3, [r5, #11]
    tshftl    r3, r3, #8
    tor       r3, r2
    tstorerh  r3, [r6, #8]
    tloadrb   r2, [r5, #12]
    tloadrb   r3, [r5, #13]
    tshftl    r3, r3, #8
    tor       r3, r2
    tstorerh  r3, [r6, #10]
    tloadrb   r2, [r5, #14]
    tloadrb   r3, [r5, #15]
    tshftl    r3, r3, #8
    tor       r3, r2
    tstorerh  r3, [r6, #12]
    tloadr    r3, .Laddr_mode_word
    tloadrb   r1, [r3, #0]
    tmov      r0, sp
    tadd      r0, r0, #10
    tjl       filter_axes
    tloadr    r7, .Laddr_last_xinput
    tadd      r0, r7, #0
    tadd      r1, r6, #0
    tmov      r2, #20
    tjl       memcmp
    tcmp      r0, #0
    tjne      .Lsubmit_xinput
    tj        .Ldesktop

.Lsubmit_xinput:
    tadd      r0, r6, #0
    tmov      r1, #20
    tjl       usb_ep1
    tadd      r3, r7, #0
    tloadm    r6!, {r0, r1, r2}
    tstorem   r3!, {r0, r1, r2}
    tloadm    r6!, {r1, r2}
    tstorem   r3!, {r1, r2}
    tj        .Ldesktop
    .align    2

.Laddr_uart_in:
    .word     uart_in
.Laddr_last_uart:
    .word     last_uart
.Laddr_report_buffer:
    .word     report_buffer
.Laddr_desktop_active:
    .word     desktop_active
.Laddr_config:
    .word     config
.Laddr_command_queue:
    .word     command_queue
.Lpool_system_tick_addr:
    .word     SYSTEM_TICK_ADDR
.Laddr_last_desktop_tick:
    .word     last_desktop_tick
.Laddr_held:
    .word     held
.Laddr_desktop_data:
    .word     desktop_data
.Laddr_last_sent:
    .word     last_sent
.Laddr_desktop_pending:
    .word     desktop_pending
.Lpool_outer_byte_mask:
    .word     0xff0000ff
.Laddr_wheel:
    .word     wheel
.Laddr_mode_word:
    .word     mode_word
.Laddr_last_xinput:
    .word     last_xinput
    .size     parse_input, .-parse_input
