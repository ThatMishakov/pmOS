    .text
    .even
    .globl   fast_atomic_read_from_user
    .type    fast_atomic_read_from_user,@function
fast_atomic_read_from_user:
    link    %fp, #-4

    | Return value
    move.l  %a0, -4(%fp)

    | Set the trampoline
    lea     cpu_struct(%pc), %a0
    move.l  %sp, 28(%a0)
    lea fast_read_failure(%pc), %a1
    move.l  %a1, 24(%a0)

    move.l  12(%fp), %a1
    move.l  8(%fp), %a0

    moves.l (%a1), %d0          | SFC is always 1
    move.l  %d0, (%a0)

    | Success
    lea     cpu_struct(%pc), %a0
    move.l  #0, 24(%a0)

    move.l -4(%fp), %a0
    move.l  #0, 0(%a0)
    move.l  #0, 4(%a0)
    move.b  #1, 8(%a0)

    unlk  %fp
    rts

fast_read_failure:
    move.l %a0, %sp
    lea 4(%sp), %fp

    | Args
    move.l #0, -(%sp)        | size_t *size = nullptr
    move.l #0, -(%sp)        | void **src = nullptr
    move.l #0, -(%sp)        | void **dst = nullptr
    move.l %a1, -(%sp)       | const void *faultung_addr
    move.l #1, -(%sp)        | access_type = 1 (read)
    move.l -4(%fp), %a0     | a0 = ReturnStr<bool> *return_value
    bsr.l user_access_page_fault
    add.l #20, %sp

    tst.l  0(%a0)
    bne common_return
    tst.l  4(%a0)
    bne common_return
    cmpi.b  #1, 8(%a0)
    bne common_return

    move.l  12(%fp), %a1
    move.l  8(%fp), %a0
    moves.l (%a1), %d0 | SFC is always 1
    move.l  %d0, (%a0)

    move.l -4(%fp), %a0
    move.l  #0, 0(%a0)
    move.l  #0, 4(%a0)
    move.b  #1, 8(%a0)

common_return:
    lea     cpu_struct(%pc), %a0
    move.l  #0, 24(%a0)
    
    move.l  -4(%fp), %a0
    unlk  %fp
    rts



    .globl fast_copy_from_user
    .type  fast_copy_from_user, @function
fast_copy_from_user:
    link.w  %fp, #-24
    move.l  #1, -24(%fp)        | Protection::Readable (1)
    bra.s   .Lcopy_common

    .globl fast_copy_to_user
    .type  fast_copy_to_user, @function
fast_copy_to_user:
    link.w  %fp, #-24
    move.l  #2, -24(%fp)        | Protection::Writeable (2)

.Lcopy_common:
    movem.l %d2-%d5, -16(%fp)
    move.l %a0, -20(%fp) | Return struct

    lea cpu_struct(%pc), %a0
    lea .Lcopy_failure(%pc), %a1
    move.l %a1, 24(%a0)
    move.l %sp, 28(%a0)

.Lcopy_retry:
    move.l  8(%fp), %a0         | dst
    move.l  12(%fp), %a1        | src
    move.l  16(%fp), %d0        | size
    cmpi.l  #1, -24(%fp)
    bne.s   .Ldo_to_user
    bsr.w   __raw_copy_from_user
    bra.s   .Lcopy_success

.Ldo_to_user:
    bsr.w   __raw_copy_to_user

.Lcopy_success:
    move.l  -20(%fp), %a0
    clr.l   0(%a0)
    clr.l   4(%a0)
    move.b  #1, 8(%a0)

.Lcopy_return:
    lea     cpu_struct(%pc), %a0
    clr.l   24(%a0)
    move.l  -20(%fp), %a0       | return sret pointer in %a0
    movem.l -16(%fp), %d2-%d5
    unlk    %fp
    rts

.Lcopy_failure:
    move.l  %a0, %sp
    lea     24(%sp), %fp

    lea     16(%fp), %a0
    move.l  %a0, -(%sp)         | size_t *size
    lea     12(%fp), %a0
    move.l  %a0, -(%sp)         | char **src
    lea     8(%fp), %a0
    move.l  %a0, -(%sp)         | char **dst
    move.l  %a1, -(%sp)         | const char *faulting_addr
    move.l  -24(%fp), -(%sp)    | unsigned access
    move.l  -20(%fp), %a0       | ReturnStr<bool> *sret
    bsr.l   user_access_page_fault
    lea     20(%sp), %sp

    tst.l   0(%a0)
    bne.s   .Lcopy_return
    tst.l   4(%a0)
    bne.s   .Lcopy_return
    cmpi.b  #1, 8(%a0)
    beq.w   .Lcopy_retry
    bra.s   .Lcopy_return




| =========================================================================
| Raw copy helpers (internal, register-calling convention)
|   %a0 = dst, %a1 = src, %d0 = size (bytes)
|   Clobbers: %d0-%d5, %a0-%a1
| =========================================================================

| __raw_copy_from_user: user (%a1, SFC=1) -> kernel (%a0, FC=5)
__raw_copy_from_user:
    tst.l   %d0
    beq.w   .Lcfu_done
    cmpi.l  #16, %d0
    blo.w   .Lcfu_small

    | Align user src (%a1) to 16-byte boundary
    move.l  %a1, %d1
    neg.l   %d1
    andi.l  #15, %d1
    beq.s   .Lcfu_bulk
    sub.l   %d1, %d0            | size >= 16, so %d0 stays >= 1

    btst    #0, %d1
    beq.s   .Lcfu_a2
    moves.b (%a1)+, %d2
    move.b  %d2, (%a0)+
.Lcfu_a2:
    btst    #1, %d1
    beq.s   .Lcfu_a4
    moves.w (%a1)+, %d2
    move.w  %d2, (%a0)+
.Lcfu_a4:
    btst    #2, %d1
    beq.s   .Lcfu_a8
    moves.l (%a1)+, %d2
    move.l  %d2, (%a0)+
.Lcfu_a8:
    btst    #3, %d1
    beq.s   .Lcfu_bulk
    moves.l (%a1)+, %d2
    moves.l (%a1)+, %d3
    movem.l %d2-%d3, (%a0)
    addq.l  #8, %a0

.Lcfu_bulk:
    move.l  %d0, %d1
    lsr.l   #4, %d1             | 16-byte block count
    beq.s   .Lcfu_tail4
.Lcfu_loop16:
    moves.l (%a1)+, %d2
    moves.l (%a1)+, %d3
    moves.l (%a1)+, %d4
    moves.l (%a1)+, %d5
    movem.l %d2-%d5, (%a0)      | reg->mem movem cannot use (%a0)+
    lea     16(%a0), %a0
    subq.l  #1, %d1
    bne.s   .Lcfu_loop16

    andi.l  #15, %d0
    beq.s   .Lcfu_done

.Lcfu_tail4:
    move.l  %d0, %d1
    lsr.l   #2, %d1
    beq.s   .Lcfu_tail2
.Lcfu_loop4:
    moves.l (%a1)+, %d2
    move.l  %d2, (%a0)+
    subq.l  #1, %d1
    bne.s   .Lcfu_loop4

.Lcfu_tail2:
    btst    #1, %d0
    beq.s   .Lcfu_tail1
    moves.w (%a1)+, %d2
    move.w  %d2, (%a0)+
.Lcfu_tail1:
    btst    #0, %d0
    beq.s   .Lcfu_done
    moves.b (%a1)+, %d2
    move.b  %d2, (%a0)+
.Lcfu_done:
    rts

.Lcfu_small:
    moves.b (%a1)+, %d2
    move.b  %d2, (%a0)+
    subq.l  #1, %d0
    bne.s   .Lcfu_small
    rts


| __raw_copy_to_user: kernel (%a1, FC=5) -> user (%a0, DFC=1)
__raw_copy_to_user:
    tst.l   %d0
    beq.w   .Lctu_done
    cmpi.l  #16, %d0
    blo.w   .Lctu_small

    | Align user dst (%a0) to 16-byte boundary
    move.l  %a0, %d1
    neg.l   %d1
    andi.l  #15, %d1
    beq.s   .Lctu_bulk
    sub.l   %d1, %d0

    btst    #0, %d1
    beq.s   .Lctu_a2
    move.b  (%a1)+, %d2
    moves.b %d2, (%a0)+
.Lctu_a2:
    btst    #1, %d1
    beq.s   .Lctu_a4
    move.w  (%a1)+, %d2
    moves.w %d2, (%a0)+
.Lctu_a4:
    btst    #2, %d1
    beq.s   .Lctu_a8
    move.l  (%a1)+, %d2
    moves.l %d2, (%a0)+
.Lctu_a8:
    btst    #3, %d1
    beq.s   .Lctu_bulk
    movem.l (%a1)+, %d2-%d3
    moves.l %d2, (%a0)+
    moves.l %d3, (%a0)+

.Lctu_bulk:
    move.l  %d0, %d1
    lsr.l   #4, %d1
    beq.s   .Lctu_tail4
.Lctu_loop16:
    movem.l (%a1)+, %d2-%d5     | mem->reg movem supports (%a1)+
    moves.l %d2, (%a0)+
    moves.l %d3, (%a0)+
    moves.l %d4, (%a0)+
    moves.l %d5, (%a0)+
    subq.l  #1, %d1
    bne.s   .Lctu_loop16

    andi.l  #15, %d0
    beq.s   .Lctu_done

.Lctu_tail4:
    move.l  %d0, %d1
    lsr.l   #2, %d1
    beq.s   .Lctu_tail2
.Lctu_loop4:
    move.l  (%a1)+, %d2
    moves.l %d2, (%a0)+
    subq.l  #1, %d1
    bne.s   .Lctu_loop4

.Lctu_tail2:
    btst    #1, %d0
    beq.s   .Lctu_tail1
    move.w  (%a1)+, %d2
    moves.w %d2, (%a0)+
.Lctu_tail1:
    btst    #0, %d0
    beq.s   .Lctu_done
    move.b  (%a1)+, %d2
    moves.b %d2, (%a0)+
.Lctu_done:
    rts

.Lctu_small:
    move.b  (%a1)+, %d2
    moves.b %d2, (%a0)+
    subq.l  #1, %d0
    bne.s   .Lctu_small
    rts

