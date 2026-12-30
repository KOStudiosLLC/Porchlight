/*
 * home_supervisor_asm.h - the supervisor reservation's addresses as plain
 * #defines, for sv_start.s (assembler) and home_supervisor.h (C) alike, so the
 * two cannot drift apart. Nothing but #defines here.
 */
#ifndef HOME_SUPERVISOR_ASM_H
#define HOME_SUPERVISOR_ASM_H

#define HSV_ASM_RES_BASE        0x02400000  /* HGA_SV_RESERVE_BASE */
#define HSV_ASM_RES_PRESENT     0x02400400  /* HsvPresentState */
#define HSV_ASM_RES_FAULT       0x02400600  /* HsvFaultRecord */
#define HSV_ASM_RES_STACK_SYS   0x02405000  /* stack tops */
#define HSV_ASM_RES_STACK_IRQ   0x02406000
#define HSV_ASM_RES_STACK_SVC   0x02407000
#define HSV_ASM_RES_STACK_FAULT 0x02408000

#endif /* HOME_SUPERVISOR_ASM_H */
