#if defined(HOME_CATALOGUE_IO) && HOME_CATALOGUE_IO && !defined(TWLSDK) && !defined(B4DS)
.syntax unified
.arm
.section .text.homeCatalogueIoHandle,"ax",%progbits
.balign 4
.global homeCatalogueIoHandle
.type homeCatalogueIoHandle,%function
homeCatalogueIoHandle:
    @ AAPCS r12 is caller-scratch. No store/push touches the old IRQ stack.
    mov r12, sp
    ldr sp, =homeCatalogueIoStack + 1040
    @ Save old SP/LR on the owned stack; preserve 8-byte call alignment.
    stmdb sp!, {r4, r5, r12, lr}
    bl homeCatalogueIoHandleBody
    ldmia sp!, {r4, r5, r12, lr}
    mov sp, r12
    bx lr
.size homeCatalogueIoHandle, .-homeCatalogueIoHandle
.pool
#endif
