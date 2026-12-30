/* guest.S - the guest image under test, embedded as it sits on the card.
 * The Makefile copies GUEST to $(OUT)/guest.hgi and passes -I $(OUT). */
    .section .rodata.guest, "a"
    .balign 32
    .global guest_hgi
guest_hgi:
    .incbin "guest.hgi"
guest_hgi_end:
    .balign 4
    .global guest_hgi_size
guest_hgi_size:
    .word guest_hgi_end - guest_hgi
