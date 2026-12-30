/* Self-contained, position-independent ARM entry. No external references,
 * absolute pointers, literal pool, BIOS calls or game state dependencies.
 * Object relocation audit is part of the probe build oracle. */
#ifdef HOME_RESIDENT_PROOF
.section .rodata.homeResidentPayload,"a",%progbits
.balign 4
.arm
.global homeResidentPayloadStart
.global homeResidentPayloadEnd
homeResidentPayloadStart:
    stmdb sp!, {r4-r12, lr}
    mov r4, sp
    mov sp, r1
    sub sp, sp, #256
    str sp, [r0, #48]       @ lastSp
    str sp, [r0, #52]       @ stackLow
    mov r2, #0
1:
    str r2, [sp, r2]
    add r2, r2, #4
    cmp r2, #256
    bne 1b
    ldr r2, [r0, #40]       @ entries
    add r2, r2, #1
    str r2, [r0, #40]
    mov r2, #2
    str r2, [r0, #36]       @ RETURNED
    mov sp, r4
    ldmia sp!, {r4-r12, lr}
    mov r0, #1
    bx lr
homeResidentPayloadEnd:
#endif
