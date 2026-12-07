    .text
    .even
    .globl  fetch_user_u32
    .type   fetch_user_u32,@function

fetch_user_u32:
    move.l  8(%sp),%a1          | a1 = user addr
    move.l  4(%sp),%a0          | a0 = destination addr
    move.l  %d2,-(%sp)          | save scratch reg (callee-saved)

    movec   %sfc,%d2            | d2 = caller's SFC, to restore
    moveq   #1,%d1
    movec   %d1,%sfc            | SFC = 1 (user data space)

    moves.l (%a1),%d0           | atomic 32-bit read from user space
    move.l  %d0,(%a0)           | store to destination

    movec   %d2,%sfc            | restore SFC
    move.l  (%sp)+,%d2          | restore d2
    rts

    .size   fetch_user_u32,.-fetch_user_u32



    .text
    .even
    .globl   fast_atomic_read_from_user
    .type    fast_atomic_read_from_user,@function
fast_atomic_read_from_user:
    link    %fp, #-48
    movem.l %d2-%d7/%a2-%a5,-40(%fp)

    | Save the SFC register
    movec   %sfc,%d0
    move.l   %d0, -44(%fp)

    | Return value
    move.l  %a0, -48(%fp)

    | Set the trampoline
    lea     cpu_struct(%pc), %a0
    move.l  %sp, 28(%a0)
    lea fast_read_failure(%pc), %a1
    move.l  %a1, 24(%a0)

    move.l  12(%fp), -(%sp)
    move.l  8(%fp), -(%sp)
    bsr.l fetch_user_u32

    | Success
    lea     cpu_struct(%pc), %a0
    move.l  #0, 24(%a0)

    move.l -48(%fp), %a0
    move.l  #0, 0(%a0)
    move.l  #0, 4(%a0)
    move.b  #1, 8(%a0)

    unlk  %fp
    rts

fast_read_failure:
    move.l %a0, %sp
    lea 48(%sp), %fp

    | Args
    move.l #0, -(%sp)        | size_t *size = nullptr
    move.l #0, -(%sp)        | void **src = nullptr
    move.l #0, -(%sp)        | void **dst = nullptr
    move.l %a1, -(%sp)       | const void *faultung_addr
    move.l #1, -(%sp)        | access_type = 1 (read)
    move.l -48(%fp), %a0     | a0 = ReturnStr<bool> *return_value
    bsr.l user_access_page_fault
    add.l #20, %sp

    tst.l  0(%a0)
    bne common_return
    tst.l  4(%a0)
    bne common_return
    cmpi.b  #1, 8(%a0)
    bne common_return

    move.l  12(%fp), -(%sp)
    move.l  8(%fp), -(%sp)
    bsr.l fetch_user_u32
    | Don't bother with poping stack here

    move.l -48(%fp), %a0
    move.l  #0, 0(%a0)
    move.l  #0, 4(%a0)
    move.b  #1, 8(%a0)

common_return:
    lea     cpu_struct(%pc), %a0
    move.l  #0, 24(%a0)

    move.l -44(%fp), %d0
    movec   %d0,%sfc

    move.l  -48(%fp), %a0
    
    movem.l -40(%fp), %d2-%d7/%a2-%a5
    unlk  %fp
    rts



    .type fast_copy_from_user, @function
    .globl fast_copy_from_user
fast_copy_from_user:
    link.w  %fp, #-48
    movem.l %d2-%d7/%a2-%a5, -40(%fp)

    move.l %a0, -48(%fp) | Return struct

    | Save the SFC register
    movec   %sfc,%d0
    move.l   %d0, -44(%fp)

    lea cpu_struct(%pc), %a0
    lea .Lon_failure(%pc), %a1
    move.l %a1, 24(%a0)
    move.l %sp, 28(%a0)

    move.l 16(%fp), -(%sp) | size
    move.l 12(%fp), -(%sp) | src
    move.l 8(%fp), -(%sp) | dst
    bsr.l copy_from_user

    | Success
    lea cpu_struct(%pc), %a0
    move.l #0, 24(%a0)

    move.l -48(%fp), %a0
    move.l  #0, 0(%a0)
    move.l  #0, 4(%a0)
    move.b  #1, 8(%a0)

    unlk  %fp
    rts

.Lon_failure:
    move.l %a0, %sp
    lea 48(%sp), %fp

    # Push arguments
    lea.l 16(%fp), %a0
    move.l %a0, -(%sp) | size_t *size
    lea.l 12(%fp), %a0
    move.l %a0, -(%sp) | const void *src
    lea.l 8(%fp), %a0
    move.l %a0, -(%sp) | void *dst
    move.l %a1, -(%sp) | unsigned access
    move.l #1, -(%sp) | unsigned access
    move.l -48(%fp), %a0 | Return struct

    bsr.l user_access_page_fault

    tst.l  0(%a0)
    bne common_return
    tst.l  4(%a0)
    bne common_return
    cmpi.b  #1, 8(%a0)
    bne common_return

    move.l 16(%fp), -(%sp) | size
    move.l 12(%fp), -(%sp) | src
    move.l 8(%fp), -(%sp) | dst
    bsr.l copy_from_user

    | Success

    move.l -48(%fp), %a0
    move.l  #0, 0(%a0)
    move.l  #0, 4(%a0)
    move.b  #1, 8(%a0)

    bra common_return
