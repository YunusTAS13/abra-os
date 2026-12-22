# ABRA OS stage2 (0x8800): A20, E820, VBE (EDID'e gore), 64-bit long mode, cekirdege gecis.
    .set BI,       0x7000
    .set E820BUF,  0x7100
    .set VBE_INFO, 0x7200
    .set MODE_INFO,0x7400
    .set EDID,     0x7500
    .code16
    .text
    .global _start
_start:
    jmp s2main
    .org 4
kernel_size: .long 0          # python yamalar
    .org 16
s2main:
    cli
    xor %ax, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss
    mov $0x0FF0, %sp
    sti
    cld
    call check_cpu
    call enable_a20
    call get_e820
    call setup_vbe
    # ---- korumali moda ----
    cli
    lgdt gdt_desc
    mov %cr0, %eax
    or $1, %eax
    mov %eax, %cr0
    ljmp $0x08, $pm32

# ---------------- gercek mod yardimcilari ----------------
check_cpu:
    pushfl
    pop %eax
    mov %eax, %ecx
    xor $0x200000, %eax
    push %eax
    popfl
    pushfl
    pop %eax
    push %ecx
    popfl
    xor %ecx, %eax
    jz no64
    mov $0x80000000, %eax
    cpuid
    cmp $0x80000001, %eax
    jb no64
    mov $0x80000001, %eax
    cpuid
    test $0x20000000, %edx
    jz no64
    ret
no64:
    mov $msg_no64, %si
    call puts
    jmp hang16
hang16:
    cli
1:  hlt
    jmp 1b

puts:
    lodsb
    test %al, %al
    jz 1f
    mov $0x0E, %ah
    mov $7, %bx
    int $0x10
    jmp puts
1:  ret

a20_test:                         # ZF=0 ise A20 acik
    push %ds
    push %es
    push %si
    push %di
    xor %ax, %ax
    mov %ax, %ds
    mov $0xFFFF, %ax
    mov %ax, %es
    mov $0x0500, %si
    mov $0x0510, %di
    movb (%si), %al
    push %ax
    movb %es:(%di), %al
    push %ax
    movb $0x00, (%si)
    movb $0xFF, %es:(%di)
    cmpb $0xFF, (%si)
    pop %ax
    movb %al, %es:(%di)
    pop %ax
    movb %al, (%si)
    pop %di
    pop %si
    pop %es
    pop %ds
    ret
kbc_wait_in:
    in $0x64, %al
    test $2, %al
    jnz kbc_wait_in
    ret
kbc_wait_out:
    in $0x64, %al
    test $1, %al
    jz kbc_wait_out
    ret
enable_a20:
    call a20_test
    jnz a20_ok
    mov $0x2401, %ax
    int $0x15
    call a20_test
    jnz a20_ok
    in $0x92, %al
    test $2, %al
    jnz 1f
    or $2, %al
    and $0xFE, %al
    out %al, $0x92
1:  call a20_test
    jnz a20_ok
    call kbc_wait_in
    mov $0xAD, %al
    out %al, $0x64
    call kbc_wait_in
    mov $0xD0, %al
    out %al, $0x64
    call kbc_wait_out
    in $0x60, %al
    push %ax
    call kbc_wait_in
    mov $0xD1, %al
    out %al, $0x64
    call kbc_wait_in
    pop %ax
    or $2, %al
    out %al, $0x60
    call kbc_wait_in
    mov $0xAE, %al
    out %al, $0x64
    call kbc_wait_in
    mov $0xFFFF, %cx
2:  call a20_test
    jnz a20_ok
    loop 2b
a20_ok:
    ret

get_e820:
    xor %ebx, %ebx
    movl $0, best_size
    movl $0, best_base
e820_loop:
    mov $0xE820, %eax
    mov $0x534D4150, %edx
    mov $24, %ecx
    mov $E820BUF, %di
    movl $1, E820BUF+20
    int $0x15
    jc e820_done
    cmp $0x534D4150, %eax
    jne e820_done
    cmpl $1, E820BUF+16
    jne e820_next
    cmpl $0, E820BUF+4
    jne e820_next
    mov E820BUF, %eax
    mov E820BUF+8, %ecx
    mov E820BUF+12, %edx
    test %edx, %edx
    jnz e820_clip
    mov %eax, %esi
    add %ecx, %esi
    jc e820_clip
    jmp e820_have
e820_clip:
    mov $0xFFFFFFFF, %esi
e820_have:
    cmp $0x100000, %esi
    jbe e820_next
    cmp $0x100000, %eax
    jae 1f
    mov $0x100000, %eax
1:  sub %eax, %esi
    cmp best_size, %esi
    jbe e820_next
    mov %esi, best_size
    mov %eax, best_base
e820_next:
    test %ebx, %ebx
    jnz e820_loop
e820_done:
    cmpl $0, best_size
    jne 2f
    movl $0x100000, best_base
    movl $0x2000000, best_size
2:  ret

setup_vbe:
    movw $0, pref_w
    movw $0, pref_h
    mov $0x4F15, %ax
    mov $1, %bx
    xor %cx, %cx
    xor %dx, %dx
    mov $EDID, %di
    int $0x10
    cmp $0x004F, %ax
    jne no_edid
    cmpb $0, EDID
    jne no_edid
    cmpb $0xFF, EDID+1
    jne no_edid
    cmpw $0, EDID+54
    je no_edid
    movzbw EDID+56, %ax
    movzbw EDID+58, %cx
    and $0xF0, %cl
    shl $4, %cx
    or %cx, %ax
    mov %ax, pref_w
    movzbw EDID+59, %ax
    movzbw EDID+61, %cx
    and $0xF0, %cl
    shl $4, %cx
    or %cx, %ax
    mov %ax, pref_h
no_edid:
    movl $0xFFFFFFFF, limit_score
    movw $6, tries
vbe_try:
    movl $0x32454256, VBE_INFO          # "VBE2"
    mov $0x4F00, %ax
    mov $VBE_INFO, %di
    int $0x10
    cmp $0x004F, %ax
    jne novbe
    cmpl $0x41534556, VBE_INFO          # "VESA"
    jne novbe
    mov VBE_INFO+0x0E, %si
    mov VBE_INFO+0x10, %ax
    mov %ax, %fs
    movl $0, best_score
    movw $0, best_mode
mode_loop:
    mov %fs:(%si), %cx
    add $2, %si
    cmp $0xFFFF, %cx
    je mode_done
    push %si
    push %cx
    mov $0x4F01, %ax
    mov $MODE_INFO, %di
    int $0x10
    pop %cx
    pop %si
    cmp $0x004F, %ax
    jne mode_loop
    mov MODE_INFO, %ax
    and $0x91, %ax
    cmp $0x91, %ax
    jne mode_loop
    cmpb $32, MODE_INFO+0x19
    jne mode_loop
    cmpb $6, MODE_INFO+0x1B
    jne mode_loop
    cmpl $0, MODE_INFO+0x28
    je mode_loop
    movzwl MODE_INFO+0x12, %eax
    movzwl MODE_INFO+0x14, %edx
    cmp $800, %eax
    jb mode_loop
    cmp $3840, %eax
    ja mode_loop
    cmp $2160, %edx
    ja mode_loop
    mov %eax, %ebx
    imul %edx, %ebx                     # alan
    movzwl pref_w, %edi
    test %edi, %edi
    jz noprefs
    cmp %edi, %eax
    jne notexact
    movzwl pref_h, %edi
    cmp %edi, %edx
    jne notexact
    mov $0x7FFFFFFF, %ebx               # tam yerel cozunurluk
    jmp compare
notexact:
    movzwl pref_w, %edi
    cmp %edi, %eax
    ja mode_loop
    movzwl pref_h, %edi
    cmp %edi, %edx
    ja mode_loop
    jmp compare
noprefs:
    cmp $2304000, %ebx                  # <= 1920x1200
    ja mode_loop
compare:
    cmp limit_score, %ebx
    jae mode_loop
    cmp best_score, %ebx
    jbe mode_loop
    mov %ebx, best_score
    mov %cx, best_mode
    jmp mode_loop
mode_done:
    cmpw $0, best_mode
    je novbe
    mov best_mode, %bx
    or $0x4000, %bx
    mov $0x4F02, %ax
    int $0x10
    cmp $0x004F, %ax
    je vbe_set
    mov best_score, %eax
    mov %eax, limit_score
    decw tries
    jnz vbe_try
    jmp novbe
vbe_set:
    mov best_mode, %cx
    mov $0x4F01, %ax
    mov $MODE_INFO, %di
    int $0x10
    # BootInfo doldur
    mov $BI, %edi
    xor %eax, %eax
    mov $20, %ecx
    rep stosl
    movl $0x41425241, BI
    movl $0, BI+4
    mov MODE_INFO+0x28, %eax
    mov %eax, BI+8
    movzwl MODE_INFO+0x12, %eax
    mov %eax, BI+16
    movzwl MODE_INFO+0x14, %eax
    mov %eax, BI+20
    movzwl MODE_INFO+0x10, %eax
    cmpw $0x0300, VBE_INFO+4
    jb 1f
    movzwl MODE_INFO+0x32, %ecx
    test %ecx, %ecx
    jz 1f
    mov %ecx, %eax
1:  mov %eax, BI+24
    mov MODE_INFO+0x20, %al
    mov %al, BI+28
    mov MODE_INFO+0x22, %al
    mov %al, BI+29
    mov MODE_INFO+0x24, %al
    mov %al, BI+30
    mov best_base, %eax
    mov %eax, BI+32
    mov best_size, %eax
    mov %eax, BI+40
    ret
novbe:
    mov $msg_novbe, %si
    call puts
    jmp hang16

# ---------------- 32-bit korumali mod ----------------
    .code32
pm32:
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss
    mov $0x0FF0, %esp
    cld
    mov $kernel_start, %esi
    mov $0x100000, %edi
    mov kernel_size, %ecx
    add $3, %ecx
    shr $2, %ecx
    rep movsl
    mov $0x1000, %edi
    xor %eax, %eax
    mov $0x1800, %ecx
    rep stosl
    movl $0x2003, 0x1000
    movl $0x3003, 0x2000
    movl $0x4003, 0x2008
    movl $0x5003, 0x2010
    movl $0x6003, 0x2018
    mov $0x3000, %edi
    mov $0x83, %eax
    mov $2048, %ecx
1:  mov %eax, (%edi)
    movl $0, 4(%edi)
    add $0x200000, %eax
    add $8, %edi
    loop 1b
    mov %cr4, %eax
    or $0x20, %eax
    mov %eax, %cr4
    mov $0x1000, %eax
    mov %eax, %cr3
    mov $0xC0000080, %ecx
    rdmsr
    or $0x100, %eax
    wrmsr
    mov %cr0, %eax
    or $0x80000000, %eax
    mov %eax, %cr0
    ljmp $0x18, $lm64

# ---------------- 64-bit uzun mod ----------------
    .code64
lm64:
    mov $0x20, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss
    mov %ax, %fs
    mov %ax, %gs
    mov %cr0, %rax
    and $0xFFFB, %ax
    or $2, %ax
    mov %rax, %cr0
    mov %cr4, %rax
    or $0x600, %rax
    mov %rax, %cr4
    mov $0x0FF0, %esp
    mov $BI, %edi
    mov $0x100000, %eax
    call *%rax
1:  cli
    hlt
    jmp 1b

# ---------------- veri ----------------
    .balign 8
gdt:
    .quad 0
    .quad 0x00CF9A000000FFFF
    .quad 0x00CF92000000FFFF
    .quad 0x00AF9A000000FFFF
    .quad 0x00CF92000000FFFF
gdt_end:
gdt_desc:
    .word gdt_end - gdt - 1
    .long gdt
best_size:   .long 0
best_base:   .long 0
best_score:  .long 0
limit_score: .long 0
best_mode:   .word 0
pref_w:      .word 0
pref_h:      .word 0
tries:       .word 0
msg_no64:    .asciz "\r\nABRA OS: Bu islemci 64-bit desteklemiyor.\r\n"
msg_novbe:   .asciz "\r\nABRA OS: VBE grafik modu bulunamadi.\r\n"
    .balign 16
    .global kernel_start
kernel_start:
