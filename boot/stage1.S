# ABRA OS stage1: El Torito (no-emulation) onyukleme imaji, 2048 bayt, 0000:7C00'a yuklenir.
# Gorev: ISO'dan "payload" (stage2 + cekirdek) sektorlerini INT13h uzantili okuma ile 0x8800'e yukler.
    .code16
    .text
    .global _start
_start:
    ljmp $0, $go            # CS:IP normallestir (5 bayt)
    .org 8
payload_lba:  .long 0       # python yamalar (2048 baytlik ISO sektoru)
payload_secs: .long 0
go:
    cli
    xor %ax, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss
    mov $0x0FF0, %sp
    sti
    cld
    mov %dl, drive
    mov $msg_load, %si
    call puts
    movw $2048, secsz
    movw $0x1E, dparams
    mov $dparams, %si
    mov $0x48, %ah
    mov drive, %dl
    int $0x13
    jc 1f
    cmpw $512, dparams+0x18
    jne 1f
    movw $512, secsz
1:
    movl $0x8800, dest
    mov payload_lba, %eax
    mov %eax, curlba
    mov payload_secs, %eax
    mov %eax, remain
rd_loop:
    cmpl $0, remain
    je done
    mov dest, %eax
    and $0xFFFF, %eax
    mov $0x10000, %ecx
    sub %eax, %ecx
    shr $11, %ecx            # 64K sinirina kadar kac sektor
    cmp $16, %ecx
    jbe 2f
    mov $16, %ecx
2:  mov remain, %eax
    cmp %eax, %ecx
    jbe 3f
    mov %eax, %ecx
3:  mov %ecx, chunk
    movb $0x10, dap
    movb $0, dap+1
    mov %ecx, %eax
    cmpw $512, secsz
    jne 4f
    shl $2, %eax
4:  mov %ax, dap+2
    movw $0, dap+4
    mov dest, %eax
    shr $4, %eax
    mov %ax, dap+6
    mov curlba, %eax
    cmpw $512, secsz
    jne 5f
    shl $2, %eax
5:  mov %eax, dap+8
    movl $0, dap+12
    mov $3, %bp
6:  mov $0x42, %ah
    mov drive, %dl
    mov $dap, %si
    int $0x13
    jnc 7f
    xor %ax, %ax
    mov drive, %dl
    int $0x13
    dec %bp
    jnz 6b
    jmp fail
7:  mov chunk, %ecx
    mov %ecx, %eax
    shl $11, %eax
    add %eax, dest
    add %ecx, curlba
    sub %ecx, remain
    mov $'.', %al
    call putc
    jmp rd_loop
done:
    mov drive, %dl
    ljmp $0, $0x8800
fail:
    mov $msg_fail, %si
    call puts
1:  hlt
    jmp 1b
puts:
    lodsb
    test %al, %al
    jz 1f
    call putc
    jmp puts
1:  ret
putc:
    mov $0x0E, %ah
    mov $7, %bx
    int $0x10
    ret
drive:   .byte 0
secsz:   .word 0
dest:    .long 0
curlba:  .long 0
remain:  .long 0
chunk:   .long 0
dap:     .skip 16
dparams: .skip 0x30
msg_load: .asciz "ABRA OS yukleniyor"
msg_fail: .asciz "\r\nDisk okuma hatasi!"
