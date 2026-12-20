// A tiny arm64 Image: exercise MTE arithmetic with tag access disabled, then
// deliberately execute UDF and verify that the guest exception handler runs.
.arch armv8.5-a+memtag
.text
.global _start
_start:
    b start
    .word 0
    .quad 0
    .quad 0x2000
    .quad 0
    .quad 0, 0, 0
    .ascii "ARM\x64"
    .word 0
start:
    ldr x9, =0x64008000
    mov sp, x9
    adr x0, vectors
    msr vbar_el1, x0
    isb
    // The stock kernel also exits to the UART after installing its vectors.
    ldr x10, =0xa9c700
    mov w11, #66
    str w11, [x10]

    ldr x8, =0xfa00000000000020
    cmp x0, x0
    irg x8, x8
    b.ne fail
    b.cc fail
    ldr x9, =0xf000000000000020
    cmp x8, x9
    b.ne fail
    mov x12, sp
    irg sp, sp
    mov x13, sp
    cmp x12, x13
    b.ne fail

    addg x8, x8, #32, #3
    ldr x9, =0xf000000000000040
    cmp x8, x9
    b.ne fail
    subg x8, x8, #32, #3
    ldr x9, =0xf000000000000020
    cmp x8, x9
    b.ne fail
    ldr x9, =0xfa00000000000020
    gmi x13, x9, xzr
    cmp x13, #1024
    b.ne fail
    subp x14, x9, x8
    cbnz x14, fail
    subps x14, x9, x8
    b.ne fail
    b.cc fail

    mov x20, #0
    udf #0
    cmp x20, #1
    b.ne fail
    mov x13, sp
    cmp x12, x13
    b.ne fail
    adr x1, success
    b print
fail:
    adr x1, failure
print:
    ldrb w2, [x1], #1
    cbz w2, stop
    str w2, [x10]
    b print
stop:
    mov w0, #8
    movk w0, #0x8400, lsl #16
    smc #0
    b .
success:
    .asciz "HVF_MTE_OK\n"
failure:
    .asciz "HVF_MTE_FAIL\n"
    .ltorg

.org 0x800
vectors:
.org 0xa00
#ifdef BRANCH_PROLOGUE
    b handler
#else
    sub sp, sp, #0x130
    b handler
#endif
.org 0xc00
handler:
    add x20, x20, #1
    mrs x21, elr_el1
    add x21, x21, #4
    msr elr_el1, x21
#ifndef BRANCH_PROLOGUE
    add sp, sp, #0x130
#endif
    eret
