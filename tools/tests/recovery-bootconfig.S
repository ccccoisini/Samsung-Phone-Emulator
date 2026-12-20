.text
.global _start
_start:
    b start
    .word 0
    .quad 0
    .quad 0x1000
    .quad 0
    .quad 0, 0, 0
    .ascii "ARM\x64"
    .word 0
start:
    ldr x10, =0xa9c700
#ifdef RECOVERY_STAGE
    adr x1, message
1:
    ldrb w2, [x1], #1
    cbz w2, 2f
    str w2, [x10]
    b 1b
2:
    mov w0, #8
#else
    ldr x10, =0x146aa65c
    mov w11, #0x5502
    movk w11, #0x7766, lsl #16
    str w11, [x10]
    mov w0, #9
#endif
    movk w0, #0x8400, lsl #16
    smc #0
    b .
message:
    .asciz "RECOVERY_BOOT_OK\n"
    .ltorg
