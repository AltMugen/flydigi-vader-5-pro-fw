/* TC32 reconstruction of update_request in update.c (RF 1.0.4.8).
 * Local branches use labels. Calls and RAM references are resolved at link time. */
#include "../tc32_constants.h"

    .section  .text.update_request,"ax",%progbits
    .code     16
    .align    2
    .global   update_request
    .thumb_func
    .type     update_request, %function
update_request:
    tpush     {r4, r5, r6, r7, lr}
    tmov      r7, fp
    tmov      r6, sl
    tmov      r5, r9
    tmov      r4, r8
    tpush     {r4, r5, r6, r7}
    tsub      sp, #24
    tadd      r4, r0, #4
    tloadrb   r2, [r0, #4]
    tloadrb   r3, [r4, #1]
    tshftl    r3, r3, #8
    tor       r3, r2
    tloadr    r2, .Lpool_update_begin
    tcmp      r3, r2
    tjne      .Lstatus
    tj        .Lstart_length

.Lstatus:
    tloadr    r2, .Laddr_update_error
    tloadrb   r5, [r2, #0]
    tcmp      r5, #0
    tjeq      .Ldispatch
    tj        .Ldone

.Ldispatch:
    tloadr    r2, .Lpool_update_end
    tcmp      r3, r2
    tjne      .Lsize
    tj        .Lfinish_length

.Lsize:
    tloadrb   r3, [r0, #2]
    tloadrb   r6, [r0, #3]
    tshftl    r6, r6, #8
    tor       r6, r3

.Llength:
    tadd      r0, r6, #0
    tmov      r1, #20
    tjl       __umodsi3
    tshftl    r0, r0, #16
    tcmp      r0, #0
    tjeq      .Lcount
    tj        .Lwrong_size

.Lcount:
    tadd      r0, r6, #0
    tmov      r1, #20
    tjl       __udivsi3
    tshftl    r0, r0, #24
    tshftr    r0, r0, #24
    tmov      r8, r0
    tmov      r3, #0
    tcmp      r8, r3
    tjne      .Lprepare_blocks
    tj        .Ldone

.Lprepare_blocks:
    tmov      r5, #0
    tloadr    r1, .Laddr_update_index
    tmov      sl, r1
    tloadr    r7, .Laddr_update_offset
    tloadr    r2, .Laddr_flash_write_page
    tmov      r9, r2
    tmov      r3, #128
    tshftl    r3, r3, #9
    tstorer   r3, [sp, #0]
    tadd      r6, r5, #0
    tj        .Lverify_block

.Lfirst_block:
    tadd      r1, r4, #2
    tloadr    r0, .Laddr_first_block
    tmov      r2, #16
    tjl       memcpy
    tloadr    r3, .Laddr_update_index
    tstorerh  r5, [r3, #0]
    tloadr    r5, .Laddr_update_offset
    tloadr    r3, [r5, #0]

.Lnext_block:
    tadd      r3, r3, #16
    tstorer   r3, [r5, #0]
    tadd      r6, r6, #1
    tshftl    r6, r6, #24
    tshftr    r6, r6, #24
    tadd      r4, r4, #20
    tcmp      r8, r6
    tjhi      .Lverify_block
    tj        .Lresult

.Lverify_block:
    tadd      r0, r4, #0
    tmov      r1, #18
    tjl       crc16
    tloadrb   r2, [r4, #18]
    tloadrb   r3, [r4, #19]
    tshftl    r3, r3, #8
    tor       r3, r2
    tcmp      r0, r3
    tjeq      .Lindex
    tj        .Lbad_block_crc

.Lindex:
    tloadrb   r3, [r4, #0]
    tloadrb   r5, [r4, #1]
    tshftl    r5, r5, #8
    tor       r5, r3
    tjeq      .Lfirst_block
    tmov      r1, sl
    tloadrh   r3, [r1, #0]
    tadd      r3, r3, #1
    tcmp      r3, r5
    tjeq      .Ladvance
    tj        .Lorder_error

.Ladvance:
    tmov      r1, sl
    tstorerh  r3, [r1, #0]
    tcmp      r3, #1
    tjeq      .Limage_length
    tloadr    r3, .Laddr_update_size
    tloadr    r2, [r3, #0]

.Llimit:
    tadd      r5, r7, #0
    tloadr    r3, [r7, #0]
    tcmp      r2, r3
    tjcs      .Lchecked
    tj        .Loverflow

.Lchecked:
    tloadr    r1, .Laddr_update_error
    tloadrb   r2, [r1, #0]
    tcmp      r2, #0
    tjne      .Lnext_block
    tshftl    r2, r3, #20
    tloadr    r1, .Laddr_image_slot
    tmov      fp, r1
    tcmp      r2, #0
    tjeq      .Lerase_page

.Lwrite:
    tmov      r1, fp
    tloadr    r0, [r1, #0]
    tadd      r0, r3, r0
    tadd      r2, r4, #2
    tmov      r1, r9
    tloadr    r3, [r1, #0]
    tmov      r1, #16
    tjl       .Lcallback
    tloadr    r3, [r7, #0]
    tj        .Lnext_block

.Lfinish_size:
    tloadr    r3, .Laddr_update_size
    tloadr    r3, [r3, #0]
    tmov      r2, #15
    tnand     r2, r3
    tjeq      .Laligned_size
    tj        .Ltail

.Laligned_size:
    tloadr    r2, .Laddr_update_index
    tloadrh   r2, [r2, #0]
    tadd      r2, r2, #1
    tshftl    r2, r2, #4
    tcmp      r2, r3
    tjne      .Lsize_error

.Lheader:
    tloadr    r6, .Laddr_flash_write_page
    tloadr    r5, .Laddr_image_slot
    tloadr    r0, [r5, #0]
    tloadr    r3, [r6, #0]
    tmov      r1, #16
    tadd      r2, r4, #0
    tjl       .Lcallback
    tloadr    r0, [r5, #0]
    tadd      r7, sp, #4
    tloadr    r3, .Laddr_flash_read_page
    tloadr    r3, [r3, #0]
    tmov      r1, #16
    tadd      r2, r7, #0
    tjl       .Lcallback
    tadd      r0, r7, #0
    tadd      r1, r4, #0
    tmov      r2, #16
    tjl       memcmp
    tcmp      r0, #0
    tjeq      .Lcrc_check
    tj        .Lheader_error

.Lcrc_check:
    tstorer   r0, [sp, #20]
    tloadr    r1, [r5, #0]
    tmov      r0, #1
    tneg      r0, r0
    tjl       check_image_crc
    tcmp      r0, #0
    tjeq      .Lcommit
    tj        .Lcrc_error

.Lcommit:
    tloadr    r3, [r5, #0]
    tloadr    r0, .Lpool_other_slot_marker_offset
    tsub      r0, r0, r3
    tloadr    r3, [r6, #0]
    tmov      r1, #4
    tadd      r2, sp, #20
    tjl       .Lcallback
    tmov      r0, #0
    tjl       reply_and_restart
    tloadr    r3, .Laddr_update_error
    tloadrb   r5, [r3, #0]

.Ldone:
    tadd      r0, r5, #0
    tadd      sp, sp, #24
    tpop      {r2, r3, r4, r5}
    tmov      r8, r2
    tmov      r9, r3
    tmov      sl, r4
    tmov      fp, r5
    tpop      {r4, r5, r6, r7, pc}

.Limage_length:
    tloadrb   r2, [r4, #11]
    tshftl    r2, r2, #8
    tloadrb   r3, [r4, #12]
    tshftl    r3, r3, #16
    tor       r2, r3
    tloadrb   r3, [r4, #10]
    tor       r2, r3
    tloadrb   r3, [r4, #13]
    tshftl    r3, r3, #24
    tor       r2, r3
    tloadr    r3, .Laddr_update_size
    tstorer   r2, [r3, #0]
    tloadr    r1, [sp, #0]
    tcmp      r2, r1
    tjls      .Llimit

.Lsize_error:
    tmov      r3, #11
    tloadr    r2, .Laddr_update_error
    tstorerb  r3, [r2, #0]
    tmov      r5, #11
    tj        .Ldone

.Lerase_page:
    tloadr    r0, [r1, #0]
    tadd      r0, r3, r0
    tjl       flash_erase_sector
    tloadr    r3, [r7, #0]
    tj        .Lwrite

.Lstart_length:
    tloadrb   r1, [r0, #2]
    tloadrb   r2, [r0, #3]
    tshftl    r2, r2, #8
    tor       r2, r1
    tcmp      r2, #2
    tjeq      .Lstart
    tj        .Lstatus

.Lstart:
    tloadr    r6, .Lpool_system_tick_addr
    tloadr    r3, [r6, #0]
    tloadr    r5, .Laddr_session_tick
    tstorer   r3, [r5, #0]
    tloadr    r1, .Laddr_vendor_active
    tmov      sl, r1
    tmov      r7, #1
    tstorerb  r7, [r1, #0]
    tjl       reset_usb_queue
    tloadr    r4, .Lpool_timer_ctrl_addr
    tloadr    r3, [r4, #0]
    tloadr    r1, .Lpool_update_timer_mask
    tmov      r8, r1
    tand      r3, r1
    tstorer   r3, [r4, #0]
    tmov      r3, #0
    tloadr    r2, .Laddr_update_word
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_update_offset
    tstorer   r3, [r2, #0]
    tloadr    r2, .Laddr_update_index
    tstorerh  r3, [r2, #0]
    tloadr    r2, .Laddr_update_size
    tstorer   r3, [r2, #0]
    tloadr    r2, .Laddr_update_error
    tmov      r9, r2
    tstorerb  r3, [r2, #0]
    tloadr    r3, .Laddr_image_slot
    tloadr    r0, [r3, #0]
    tjl       flash_erase_sector
    tloadr    r3, [r4, #0]
    tmov      r1, r8
    tand      r3, r1
    tstorer   r3, [r4, #0]
    tloadr    r3, .Laddr_update_active
    tstorerb  r7, [r3, #0]
    tloadr    r3, [r6, #0]
    tstorer   r3, [r5, #0]
    tmov      r3, sl
    tstorerb  r7, [r3, #0]
    tmov      r1, r9
    tloadrb   r5, [r1, #0]
    tj        .Ldone

.Lwrong_size:
    tmov      r3, #9
    tloadr    r2, .Laddr_update_error
    tstorerb  r3, [r2, #0]
    tmov      r5, #9
    tj        .Ldone

.Lfinish_length:
    tloadrb   r3, [r0, #2]
    tloadrb   r6, [r0, #3]
    tshftl    r6, r6, #8
    tor       r6, r3
    tcmp      r6, #6
    tjeq      .Lfinish_marker
    tj        .Llength

.Lfinish_marker:
    tloadr    r4, .Laddr_first_block
    tloadr    r2, [r4, #8]
    tloadr    r3, .Lpool_image_marker
    tcmp      r2, r3
    tjne      .Lbad_marker
    tj        .Lfinish_size

.Lbad_marker:
    tmov      r3, #10
    tloadr    r1, .Laddr_update_error
    tstorerb  r3, [r1, #0]
    tmov      r5, #10
    tj        .Ldone

.Lbad_block_crc:
    tmov      r3, #3
    tloadr    r1, .Laddr_update_error
    tstorerb  r3, [r1, #0]
    tmov      r5, #3
    tj        .Ldone

.Lresult:
    tloadr    r2, .Laddr_update_error
    tloadrb   r5, [r2, #0]
    tj        .Ldone

.Ltail:
    tbclr     r3, r2
    tloadr    r2, .Laddr_update_index
    tloadrh   r2, [r2, #0]
    tshftl    r2, r2, #4
    tcmp      r3, r2
    tjne      .Loverflow
    tj        .Lheader

.Loverflow:
    tmov      r3, #11
    tloadr    r1, .Laddr_update_error
    tstorerb  r3, [r1, #0]
    tmov      r5, #11
    tj        .Ldone

.Lorder_error:
    tmov      r3, #1
    tloadr    r2, .Laddr_update_error
    tstorerb  r3, [r2, #0]
    tmov      r5, #1
    tj        .Ldone

.Lheader_error:
    tloadr    r0, [r5, #0]
    tjl       flash_erase_sector
    tmov      r3, #4
    tloadr    r2, .Laddr_update_error
    tstorerb  r3, [r2, #0]
    tmov      r5, #4
    tj        .Ldone

.Lcrc_error:
    tloadr    r0, [r5, #0]
    tjl       flash_erase_sector
    tmov      r3, #7
    tloadr    r1, .Laddr_update_error
    tstorerb  r3, [r1, #0]
    tmov      r5, #7
    tj        .Ldone

.Lpool_update_begin:
    .word     UPDATE_BEGIN
.Laddr_update_error:
    .word     update_error
.Lpool_update_end:
    .word     UPDATE_END
.Laddr_update_index:
    .word     update_index
.Laddr_update_offset:
    .word     update_offset
.Laddr_flash_write_page:
    .word     flash_write_page
.Laddr_first_block:
    .word     first_block
.Laddr_update_size:
    .word     update_size
.Laddr_image_slot:
    .word     image_slot
.Laddr_flash_read_page:
    .word     flash_read_page
.Lpool_other_slot_marker_offset:
    .word     IMAGE_SLOT_SIZE + IMAGE_MARKER_OFFSET
.Lpool_system_tick_addr:
    .word     SYSTEM_TICK_ADDR
.Laddr_session_tick:
    .word     session_tick
.Laddr_vendor_active:
    .word     vendor_active
.Lpool_timer_ctrl_addr:
    .word     TIMER_CTRL_ADDR
.Lpool_update_timer_mask:
    .word     ~UPDATE_TIMER_BIT
.Laddr_update_word:
    .word     update_word
.Laddr_update_active:
    .word     update_active
.Lpool_image_marker:
    .word     IMAGE_MARKER

.Lcallback:
    tjex      r3
    .align    2
    .size     update_request, .-update_request
