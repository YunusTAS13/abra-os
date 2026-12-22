# ABRA OS cekirdek girisi. Ayni ikili hem BIOS (long mode, stage2'den) hem UEFI (PE sarmali) hem host testi icin.
    .section .text.start,"ax"
    .global _start
_start:
    jmp bios_entry
    .org 0x10
    .ascii "ABRAKRNL"
    .quad _end - _start          # 0x18 bellekteki boyut
    .quad __file_end - _start    # 0x20 dosya boyutu
    .quad efi_entry - _start     # 0x28
    .quad bios_entry - _start    # 0x30
    .org 0x40

    .text
    .global bios_entry
bios_entry:                      # SysV: rdi = BootInfo* (kesmeler stage2'de kapatildi)
    cld
    mov %rdi, %r15
    lea stack_top(%rip), %rsp
    lea __image_start(%rip), %rdi
    lea __rela_start(%rip), %rsi
    lea __rela_end(%rip), %rdx
    call do_reloc
    lea __bss_start(%rip), %rdi
    lea __bss_end(%rip), %rcx
    sub %rdi, %rcx
    xor %eax, %eax
    rep stosb
    mov %r15, %rdi
    xor %ebp, %ebp
    call bios_entry_c
1:  cli
    hlt
    jmp 1b

    .global efi_entry
efi_entry:                       # MS ABI: rcx = ImageHandle, rdx = SystemTable
    mov %rcx, %r12
    mov %rdx, %r13
    cld
    lea stack_top(%rip), %rsp
    lea __image_start(%rip), %rdi
    lea __rela_start(%rip), %rsi
    lea __rela_end(%rip), %rdx
    call do_reloc
    lea __bss_start(%rip), %rdi
    lea __bss_end(%rip), %rcx
    sub %rdi, %rcx
    xor %eax, %eax
    rep stosb
    mov %r12, %rdi
    mov %r13, %rsi
    xor %ebp, %ebp
    call efi_entry_c
1:  hlt
    jmp 1b

# ---- BIOS yolu istisna giris noktalari ----
    .macro ISR n
isr\n:
    push $0
    push $\n
    jmp isr_common
    .endm
    .macro ISRE n
isr\n:
    push $\n
    jmp isr_common
    .endm
    ISR 0
    ISR 1
    ISR 2
    ISR 3
    ISR 4
    ISR 5
    ISR 6
    ISR 7
    ISRE 8
    ISR 9
    ISRE 10
    ISRE 11
    ISRE 12
    ISRE 13
    ISRE 14
    ISR 15
    ISR 16
    ISRE 17
    ISR 18
    ISR 19
    ISR 20
    ISR 21
    ISR 22
    ISR 23
    ISR 24
    ISR 25
    ISR 26
    ISR 27
    ISR 28
    ISR 29
    ISRE 30
    ISR 31
isr_common:
    cld
    mov %rsp, %rdi               # [rsp]=vec, [rsp+8]=err, [rsp+16]=rip
    and $-16, %rsp
    call exc_handler
1:  cli
    hlt
    jmp 1b

    .section .rodata
    .global isr_table
    .align 8
isr_table:
    .irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    .quad isr\n
    .endr

    .section .bss
    .align 4096
    .skip 262144
stack_top:
    .section .note.GNU-stack,"",@progbits
