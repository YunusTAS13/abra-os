# ABRA OS hibrit MBR: ISO'yu dd/Rufus(DD) ile USB'ye yazinca BIOS acilisi icin.
# Kendini 0x0600'e tasir, ISO icindeki stage1'i (4 x 512B) 0x7C00'a okur ve calistirir.
    .code16
    .text
    .global _start
_start:
    cli
    xor %ax, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss
    mov $0x7C00, %sp
    mov $0x7C00, %si
    mov $0x0600, %di
    mov $256, %cx
    cld
    rep movsw
    ljmp $0, $relo
relo:
    sti
    mov %dl, drive
    mov $0x42, %ah
    mov $dap, %si
    int $0x13
    jc fail
    mov drive, %dl
    ljmp $0, $0x7C00
fail:
    mov $0x0E21, %ax        # '!'
    xor %bx, %bx
    int $0x10
1:  hlt
    jmp 1b
drive: .byte 0
    .balign 4
    .global dap
dap:
    .byte 0x10, 0
    .word 4
    .word 0x7C00, 0
    .quad 0                 # python yamalar: stage1 LBA * 4
    .org 446
    .skip 64
    .word 0xAA55
