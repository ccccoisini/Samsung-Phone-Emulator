// Exercise the DWC3/Qualcomm VBUS gate through guest MMIO. In particular,
// a live virtual cable must not reconnect a controller whose VBUS is withdrawn.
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
    ldr x19, =0x0a60c704 // DCTL
    ldr x20, =0x0a60c70c // DSTS
    ldr x21, =0x0a6f8810 // QSCRATCH_HS_PHY_CTRL
    mov w22, #0x80000000
    mov w23, #0x100000

    // The host cable is attached, but the board has not supplied VBUS yet.
    str wzr, [x21]
    str w22, [x19]
    bl delay
    ldr w0, [x20]
    ubfx w0, w0, #18, #4
    cmp w0, #4
    b.ne fail

    // An enabled controller without a link is idle, not halted.
    ldr w0, [x20]
    tbz w0, #23, fail
    tbnz w0, #22, fail

    str w23, [x21]
    bl delay
    ldr w0, [x20]
    ubfx w0, w0, #18, #4
    cbnz w0, fail

    // Withdraw VBUS while the controller and the host are still running.
    str wzr, [x21]
    bl delay
    ldr w0, [x20]
    ubfx w0, w0, #18, #4
    cmp w0, #4
    b.ne fail

    // A software reset/restart during that interval cannot reconnect it.
    mov w0, #0x40000000
    str w0, [x19]
    str w22, [x19]
    bl delay
    ldr w0, [x20]
    ubfx w0, w0, #18, #4
    cmp w0, #4
    b.ne fail

    // Restoring VBUS allows normal enumeration again.
    str w23, [x21]
    bl delay
    ldr w0, [x20]
    ubfx w0, w0, #18, #4
    cbnz w0, fail
    adr x1, passed
    b print
fail:
    adr x1, failed
print:
    ldr x10, =0xa9c700
1:
    ldrb w2, [x1], #1
    cbz w2, stop
    str w2, [x10]
    b 1b
stop:
    mov w0, #8
    movk w0, #0x8400, lsl #16
    smc #0
    b .
delay:
    // Give the virtual USB host time to service the cable and controller.
    mrs x15, cntfrq_el0
    mov x16, #20
    udiv x15, x15, x16
    mrs x16, cntvct_el0
    add x15, x15, x16
2:
    mrs x16, cntvct_el0
    cmp x16, x15
    b.lo 2b
    ret
passed: .asciz "USB_VBUS_OK\n"
failed: .asciz "USB_VBUS_FAIL\n"
.ltorg
