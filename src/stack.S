.set noreorder
.text
.globl mission_stack
mission_stack:
    move $t0,$sp
    la $sp,__stack_top
    addiu $sp,$sp,-64
    sw $t0,16($sp)
    sw $ra,20($sp)
    .set off,24
    .irp r,16,17,18,19,20,21,22,23,30
        sw $\r,off($sp)
        .set off,off+4
    .endr
    jal mission_main
    nop
    b resume
    nop
.globl mission_abort
mission_abort:
    la $sp,__stack_top
    addiu $sp,$sp,-64
    li $v0,1
resume:
    .set off,24
    .irp r,16,17,18,19,20,21,22,23,30
        lw $\r,off($sp)
        .set off,off+4
    .endr
    lw $ra,20($sp)
    lw $sp,16($sp)
    jr $ra
    nop
.macro svc name,id
.globl \name
\name:
    li $v0,2
    li $v1,\id
    syscall
    nop
    jr $ra
    nop
.endm
svc remove_file,9
svc rename_file,10
svc space,18
