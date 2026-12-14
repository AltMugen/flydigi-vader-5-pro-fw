/* TC32 reconstruction of run_cycle in cycle.c (RF 1.0.4.8).
 * Local branches use labels. Calls and RAM references are resolved at link time. */
#include "../tc32_constants.h"

    .section  .text.run_cycle,"ax",%progbits
    .code     16
    .align    2
    .global   run_cycle
    .thumb_func
    .type     run_cycle, %function
run_cycle:
    tpush     {r4, r5, r6, r7, lr}
    tmov      r7, r8
    tpush     {r7}
    tsub      sp, #32
    tjl       expire_output
    tjl       poll_usb
    tjl       service_vendor
    tjl       update_path
    tloadr    r4, .Laddr_config
    tloadrb   r3, [r4, #10]
    tcmp      r3, #2
    tjne      .Lcheck_power
    tj        .Lemi

.Lcheck_power:
    tloadr    r6, .Lpool_gpio_b_in_addr
    tloadrb   r2, [r6, #0]
    tmov      r5, #1
    tnand     r5, r2
    tjne      .Lmode
    tj        .Ldebounce

.Lmode:
    tcmp      r3, #1
    tjeq      .Lradio
    tcmp      r3, #0
    tjne      .Lcheck_emi
    tj        .Lrepeat

.Lcheck_emi:
    tcmp      r3, #2
    tjne      .Lready
    tj        .Lemi

.Lready:
    tloadr    r2, .Laddr_system_ready
    tloadrb   r3, [r2, #0]
    tcmp      r3, #1
    tjne      .Lclear_pairing_or_notify
    tj        .Lready_tick

.Lclear_pairing_or_notify:
    tloadrb   r5, [r4, #11]
    tcmp      r5, #1
    tjne      .Lcompare_mode
    tj        .Lforget

.Lcompare_mode:
    tloadrb   r2, [r4, #10]
    tloadr    r3, .Laddr_flags
    tloadrb   r1, [r3, #0]
    tcmp      r1, r2
    tjne      .Lchange_mode
    tj        .Lsame_mode

.Lchange_mode:
    tstorerb  r2, [r3, #0]
    tmov      r3, #1
    tstorerb  r3, [r4, #12]

.Lnotify:
    tmov      r5, sp
    tmov      r3, #0
    tstorer   r3, [sp, #4]
    tstorer   r3, [sp, #8]
    tstorer   r3, [sp, #12]
    tstorer   r3, [sp, #16]
    tstorer   r3, [sp, #20]
    tstorer   r3, [sp, #24]
    tstorer   r3, [sp, #28]
    tmov      r3, #90
    tstorerb  r3, [r5, #0]
    tmov      r3, #165
    tstorerb  r3, [r5, #1]
    tmov      r3, #238
    tstorerb  r3, [r5, #2]
    tmov      r3, #240
    tstorerb  r3, [r5, #3]
    tcmp      r2, #0
    tjeq      .Lwired_status
    tj        .Llink_report

.Lwired_status:
    tmov      r3, #1
    tstorerb  r3, [r5, #4]
    tmov      r3, #2
    tstorerb  r3, [r5, #5]

.Lversion:
    tmov      r3, #72
    tstorerb  r3, [r5, #6]
    tmov      r3, #16
    tstorerb  r3, [r5, #7]
    tmov      r0, sp
    tadd      r0, r0, #2
    tmov      r1, #29
    tjl       byte_sum
    tstorerb  r0, [r5, #31]
    tmov      r0, #32
    tmov      r1, sp
    tjl       uart_reply
    tmov      r3, #0
    tstorerb  r3, [r4, #12]

.Lstats:
    tloadr    r2, .Lpool_system_tick_addr
    tloadr    r0, [r2, #0]
    tloadr    r3, .Laddr_stats_tick
    tloadr    r1, [r3, #0]
    tsub      r0, r0, r1
    tloadr    r1, .Lpool_ticks_1000ms
    tcmp      r0, r1
    tjls      .Ldone
    tloadr    r2, [r2, #0]
    tstorer   r2, [r3, #0]
    tmov      r3, #0
    tloadr    r2, .Laddr_stat_3ada
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_stat_39a8
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_stat_3954
    tstorerh  r3, [r2, #0]
    tstorerh  r3, [r2, #2]
    tstorerh  r3, [r2, #4]
    tstorerh  r3, [r2, #6]
    tloadr    r2, .Laddr_stat_2fea
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_stat_31dc
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_stat_2ffa
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_stat_31e8
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_bad_frames
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_stat_2f84
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_stat_2fe0
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_stat_2fe2
    tstorerh  r3, [r2, #0]

.Ldone:
    tadd      sp, sp, #32
    tpop      {r2}
    tmov      r8, r2
    tpop      {r4, r5, r6, r7, pc}

.Lradio:
    tloadr    r3, .Laddr_seq_changed
    tloadrb   r2, [r3, #0]
    tcmp      r2, #0
    tjne      .Lack

.Lcounts:
    tloadrb   r3, [r4, #15]
    tcmp      r3, #0
    tjeq      .Ltx
    tcmp      r3, #1
    tjne      .Lcheck_phase
    tj        .Lcheck_time

.Lcheck_phase:
    tcmp      r3, #2
    tjne      .Ltx
    tj        .Lstart_count

.Ltx:
    tjl       service_tx
    tloadr    r2, .Lpool_system_tick_addr
    tloadr    r0, [r2, #0]
    tloadr    r3, .Laddr_score_tick
    tloadr    r1, [r3, #0]
    tsub      r0, r0, r1
    tloadr    r1, .Lpool_ticks_1000ms
    tcmp      r0, r1
    tjls      .Lreport
    tloadr    r2, [r2, #0]
    tstorer   r2, [r3, #0]
    tloadrb   r6, [r4, #14]
    tcmp      r6, #1
    tjne      .Lscores
    tj        .Ldiagnostic

.Lscores:
    tloadr    r7, .Laddr_timeout_count
    tloadr    r6, .Laddr_channel_misses

.Lreset_scores:
    tjl       score_channels
    tmov      r2, #0
    tstorerh  r2, [r7, #0]
    tadd      r3, r6, #0
    tstorem   r3!, {r2}
    tstorer   r2, [r6, #4]
    tadd      r3, r3, #4
    tstorem   r3!, {r2}
    tstorem   r3!, {r2}
    tstorer   r2, [r3, #0]

.Lreport:
    tloadrb   r3, [r4, #10]
    tcmp      r3, #2
    tjeq      .Lstats

.Lcheck_ready:
    tloadr    r2, .Laddr_system_ready
    tloadrb   r3, [r2, #0]
    tcmp      r3, #1
    tjeq      .Lready_tick
    tj        .Lclear_pairing_or_notify

.Lready_tick:
    tloadr    r0, .Lpool_system_tick_addr
    tloadr    r6, [r0, #0]
    tloadr    r1, .Laddr_system_tick
    tloadr    r5, [r1, #0]
    tsub      r6, r6, r5
    tloadr    r5, .Lpool_ticks_500ms
    tcmp      r6, r5
    tjls      .Lstats
    tloadr    r0, [r0, #0]
    tstorer   r0, [r1, #0]
    tstorerb  r3, [r4, #12]
    tloadr    r3, .Laddr_start_state
    tloadrb   r1, [r3, #0]
    tcmp      r1, #0
    tjeq      .Lready_end
    tsub      r1, #1
    tshftl    r1, r1, #24
    tshftr    r1, r1, #24
    tstorerb  r1, [r3, #0]
    tcmp      r1, #0
    tjeq      .Lready_end
    tj        .Lclear_pairing_or_notify

.Lready_end:
    tmov      r3, #0
    tstorerb  r3, [r2, #0]
    tj        .Lclear_pairing_or_notify

.Llink_report:
    tmov      r3, #2
    tstorerb  r3, [r5, #4]
    tloadr    r2, .Laddr_link_state
    tloadrb   r2, [r2, #0]
    tcmp      r2, #2
    tjls      .Lseeking
    tloadr    r3, .Laddr_link_up
    tloadrb   r3, [r3, #0]
    tcmp      r3, #0
    tjne      .Llinked
    tmov      r2, #1
    tloadr    r3, .Laddr_previous_link
    tstorerb  r2, [r3, #0]
    tj        .Lversion

.Lrepeat:
    tjl       repeat_output
    tloadrb   r3, [r4, #10]
    tcmp      r3, #2
    tjne      .Lcheck_ready
    tj        .Lstats

.Ldebounce:
    tloadr    r0, .Lpool_delay_10000us
    tjl       sleep_us
    tloadrb   r3, [r6, #0]
    tnand     r5, r3
    tjeq      .Lsuspend
    tloadrb   r3, [r4, #10]
    tj        .Lmode

.Lseeking:
    tstorerb  r3, [r5, #5]
    tloadr    r2, .Laddr_previous_link
    tstorerb  r3, [r2, #0]
    tj        .Lversion

.Lack:
    tmov      r2, #0
    tstorerb  r2, [r3, #0]
    tloadr    r5, .Laddr_command_queue
    tadd      r0, r5, #0
    tjl       queue_size
    tcmp      r0, #0
    tjeq      .Lcounts
    tadd      r0, r5, #0
    tjl       queue_front
    tloadrb   r3, [r0, #1]
    tcmp      r3, #0
    tjeq      .Lcounts
    tsub      r3, #1
    tshftl    r3, r3, #24
    tshftr    r3, r3, #24
    tstorerb  r3, [r0, #1]
    tcmp      r3, #0
    tjne      .Lcounts
    tadd      r0, r5, #0
    tjl       queue_pop
    tj        .Lcounts

.Lsuspend:
    tmov      r0, #11
    tjl       analog_read
    tmov      r1, #127
    tand      r1, r0
    tmov      r0, #11
    tjl       analog_write
    tloadr    r3, .Laddr_sleep_hook
    tloadr    r5, [r3, #0]
    tmov      r0, #48
    tmov      r1, #1
    tmov      r2, #0
    tmov      r3, #0
    tjl       .Lsleep
    tloadrb   r3, [r4, #10]
    tj        .Lmode

.Lsame_mode:
    tcmp      r2, #1
    tjeq      .Lcompare_link

.Ldirty:
    tloadrb   r3, [r4, #12]
    tcmp      r3, #0
    tjne      .Lsend_status
    tj        .Lstats

.Lsend_status:
    tj        .Lnotify

.Lemi:
    tloadr    r5, .Laddr_emi_state
    tloadrb   r3, [r5, #0]
    tcmp      r3, #1
    tjeq      .Ltone
    tcmp      r3, #3
    tjne      .Lreport
    tjl       rf_emi_stop
    tloadr    r0, .Lpool_delay_50000us
    tjl       sleep_us

.Ltone:
    tloadrb   r0, [r5, #2]
    tmov      r1, #1
    tloadrsb  r1, [r5, r1]
    tjl       single_tone
    tmov      r3, #2
    tstorerb  r3, [r5, #0]
    tj        .Lreport

.Lforget:
    tjl       clear_unit
    tjl       drop_link
    tmov      r2, #2
    tloadr    r3, .Laddr_link_state
    tstorerb  r2, [r3, #0]
    tmov      r3, #0
    tstorerb  r3, [r4, #11]
    tstorerb  r5, [r4, #12]
    tloadrb   r2, [r4, #10]
    tj        .Lnotify

.Llinked:
    tmov      r3, #1
    tstorerb  r3, [r5, #5]
    tmov      r2, #3
    tloadr    r3, .Laddr_previous_link
    tstorerb  r2, [r3, #0]
    tj        .Lversion

.Lstart_count:
    tmov      r1, sp
    tmov      r5, #0
    tstorer   r5, [sp, #4]
    tstorer   r5, [sp, #8]
    tstorer   r5, [sp, #12]
    tstorer   r5, [sp, #16]
    tstorer   r5, [sp, #20]
    tstorer   r5, [sp, #24]
    tstorer   r5, [sp, #28]
    tmov      r3, #90
    tstorerb  r3, [r1, #0]
    tmov      r3, #165
    tstorerb  r3, [r1, #1]
    tmov      r3, #251
    tstorerb  r3, [r1, #2]
    tmov      r3, #6
    tstorerb  r3, [r1, #3]
    tmov      r6, #3
    tstorerb  r6, [r1, #4]
    tloadr    r0, .Laddr_command_queue
    tmov      r2, #32
    tjl       queue_command
    tcmp      r0, #0
    tjne      .Lreset_count
    tj        .Ltx

.Lreset_count:
    tstorerb  r6, [r4, #15]
    tloadr    r3, .Laddr_packet_counter
    tstorerh  r5, [r3, #0]
    tstorerh  r5, [r3, #2]
    tloadr    r3, .Lpool_system_tick_addr
    tloadr    r2, [r3, #0]
    tloadr    r3, .Laddr_count_start
    tstorer   r2, [r3, #0]
    tj        .Ltx

.Lcompare_link:
    tloadr    r3, .Laddr_link_state
    tloadrb   r3, [r3, #0]
    tcmp      r3, #2
    tjls      .Lcompare_seeking
    tj        .Lcompare_up

.Lcompare_seeking:
    tloadr    r3, .Laddr_previous_link
    tloadrb   r3, [r3, #0]
    tcmp      r3, #2
    tjeq      .Ldirty
    tstorerb  r2, [r4, #12]
    tj        .Lnotify

.Lcheck_time:
    tloadr    r6, .Lpool_system_tick_addr
    tloadr    r1, [r6, #0]
    tloadr    r5, .Laddr_count_start
    tloadr    r2, [r5, #0]
    tsub      r1, r1, r2
    tloadr    r2, .Lpool_ticks_1000ms
    tcmp      r1, r2
    tjhi      .Lsend_count
    tj        .Ltx

.Lsend_count:
    tmov      r1, sp
    tmov      r2, #0
    tstorer   r2, [sp, #4]
    tstorer   r2, [sp, #8]
    tstorer   r2, [sp, #12]
    tstorer   r2, [sp, #16]
    tstorer   r2, [sp, #20]
    tstorer   r2, [sp, #24]
    tstorer   r2, [sp, #28]
    tmov      r2, #90
    tstorerb  r2, [r1, #0]
    tmov      r2, #165
    tstorerb  r2, [r1, #1]
    tmov      r2, #251
    tstorerb  r2, [r1, #2]
    tstorerb  r3, [r1, #3]
    tloadr    r3, .Laddr_packet_counter
    tloadrh   r2, [r3, #0]
    tadd      r2, r2, #1
    tstorerb  r2, [r1, #5]
    tasr      r2, r2, #8
    tstorerb  r2, [r1, #6]
    tloadrh   r3, [r3, #2]
    tstorerb  r3, [r1, #9]
    tshftr    r3, r3, #8
    tstorerb  r3, [r1, #10]
    tloadr    r0, .Laddr_command_queue
    tmov      r2, #32
    tjl       queue_command
    tcmp      r0, #0
    tjne      .Lcount_sent
    tj        .Ltx

.Lcount_sent:
    tloadr    r3, [r6, #0]
    tstorer   r3, [r5, #0]
    tmov      r3, #2
    tstorerb  r3, [r4, #15]
    tj        .Ltx
    .align    2

.Laddr_config:
    .word     config
.Lpool_gpio_b_in_addr:
    .word     GPIO_B_IN_ADDR
.Laddr_system_ready:
    .word     system_ready
.Laddr_flags:
    .word     flags
.Lpool_system_tick_addr:
    .word     SYSTEM_TICK_ADDR
.Laddr_stats_tick:
    .word     stats_tick
.Lpool_ticks_1000ms:
    .word     TICKS_MS(1000)
.Laddr_stat_3ada:
    .word     stat_3ada
.Laddr_stat_39a8:
    .word     stat_39a8
.Laddr_stat_3954:
    .word     stat_3954
.Laddr_stat_2fea:
    .word     stat_2fea
.Laddr_stat_31dc:
    .word     stat_31dc
.Laddr_stat_2ffa:
    .word     stat_2ffa
.Laddr_stat_31e8:
    .word     stat_31e8
.Laddr_bad_frames:
    .word     bad_frames
.Laddr_stat_2f84:
    .word     stat_2f84
.Laddr_stat_2fe0:
    .word     stat_2fe0
.Laddr_stat_2fe2:
    .word     stat_2fe2
.Laddr_seq_changed:
    .word     seq_changed
.Laddr_score_tick:
    .word     score_tick
.Laddr_timeout_count:
    .word     timeout_count
.Laddr_channel_misses:
    .word     channel_misses
.Laddr_system_tick:
    .word     system_tick
.Lpool_ticks_500ms:
    .word     TICKS_MS(500)
.Laddr_start_state:
    .word     start_state
.Laddr_link_state:
    .word     link_state
.Laddr_link_up:
    .word     link_up
.Laddr_previous_link:
    .word     previous_link
.Lpool_delay_10000us:
    .word     10000
.Laddr_command_queue:
    .word     command_queue
.Laddr_sleep_hook:
    .word     sleep_hook
.Laddr_emi_state:
    .word     emi_state
.Lpool_delay_50000us:
    .word     50000
.Laddr_packet_counter:
    .word     packet_counter
.Laddr_count_start:
    .word     count_start

.Lcompare_up:
    tcmp      r3, #3
    tjeq      .Llast_up
    tj        .Ldirty

.Llast_up:
    tloadr    r3, .Laddr_link_up_2
    tloadrb   r3, [r3, #0]
    tcmp      r3, #0
    tjne      .Lcheck_up_flag
    tloadr    r3, .Laddr_previous_link_2
    tloadrb   r3, [r3, #0]
    tcmp      r3, #1
    tjne      .Ldisconnected
    tj        .Ldirty

.Ldisconnected:
    tstorerb  r2, [r4, #12]
    tj        .Lnotify

.Ldiagnostic:
    tloadr    r3, .Laddr_command_queue_2
    tmov      r8, r3
    tadd      r0, r3, #0
    tjl       queue_size
    tcmp      r0, #0
    tjeq      .Lcheck_misses
    tj        .Lscores

.Lcheck_misses:
    tmov      r5, sp
    tstorer   r0, [sp, #4]
    tstorer   r0, [sp, #8]
    tstorer   r0, [sp, #12]
    tstorer   r0, [sp, #16]
    tstorer   r0, [sp, #20]
    tstorer   r0, [sp, #24]
    tstorer   r0, [sp, #28]
    tmov      r3, #90
    tstorerb  r3, [r5, #0]
    tmov      r3, #165
    tstorerb  r3, [r5, #1]
    tmov      r3, #248
    tstorerb  r3, [r5, #2]
    tstorerb  r6, [r5, #3]
    tloadr    r7, .Laddr_timeout_count_2
    tloadrh   r3, [r7, #0]
    tstorerb  r3, [r5, #5]
    tloadrh   r3, [r7, #0]
    tshftr    r3, r3, #8
    tstorerb  r3, [r5, #6]
    tloadr    r6, .Laddr_channel_misses_2
    tadd      r3, r6, #0
    tmov      r2, sp
    tadd      r2, r2, #7
    tadd      r0, r6, #0
    tadd      r0, r0, #20

.Lpack_misses:
    tloadrh   r1, [r3, #0]
    tstorerb  r1, [r2, #0]
    tadd      r3, r3, #2
    tadd      r2, r2, #1
    tcmp      r3, r0
    tjne      .Lpack_misses
    tmov      r3, #2
    tstorerb  r3, [r5, #17]
    tmov      r0, r8
    tmov      r1, sp
    tmov      r2, #32
    tjl       queue_command
    tj        .Lreset_scores

.Lcheck_up_flag:
    tcmp      r3, #1
    tjeq      .Lcompare_last
    tj        .Ldirty

.Lcompare_last:
    tloadr    r3, .Laddr_previous_link_2
    tloadrb   r3, [r3, #0]
    tcmp      r3, #3
    tjne      .Llinked_dirty
    tj        .Ldirty

.Llinked_dirty:
    tstorerb  r2, [r4, #12]
    tj        .Lnotify
    .align    2

.Laddr_link_up_2:
    .word     link_up
.Laddr_previous_link_2:
    .word     previous_link
.Laddr_command_queue_2:
    .word     command_queue
.Laddr_timeout_count_2:
    .word     timeout_count
.Laddr_channel_misses_2:
    .word     channel_misses

.Lsleep:
    tjex      r5
    .align    2
    .size     run_cycle, .-run_cycle
