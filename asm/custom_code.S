.section __TEXT,__text
.global start
start:
    sub sp, sp, #0x60
    mov x1, #0x1
    mov x2, #0x2
    stp x1, x2, [sp]
    ldp x3, x4, [sp]

    adr x0, vec_table
    msr VBAR_EL1, x0

    adr x0, vec_table
    msr VBAR_EL2, x0

    mov x0, xzr
    mov x1, #0xffffffff
1:
    add x0, x0, #1
    cmp x0, x1
    bne 1b
    brk #0

    adr x0, vec_table
    msr VBAR_EL1, x0

    nop
    nop
    mrs x0, VBAR_EL2
1:
    // timer counter
    mrs x0, CNTVCT_EL0
    b 1b

    // cause exception
    mrs x0, VBAR_EL2

    mov x0, 10
    add x0, x0, 1
    add x0, x0, 1
    add x0, x0, 1
    add x0, x0, 1
    add x0, x0, 1
    nop
    nop
    nop
    b -8

//
// EXCEPTION VECTOR TABLE
//

.org 0x800
// CurrentEL -> SP_EL0
vec_table:
    brk #0
.balign 0x80
    b .
.balign 0x80
    b .
.balign 0x80
    b .

// CurrentEL -> SP_EL1
.balign 0x80
    b .
.balign 0x80
    b .
.balign 0x80
    b .
.balign 0x80
    b .

// LowerEL (A64)
.balign 0x80
    b .
.balign 0x80
    b .
.balign 0x80
    b .
.balign 0x80
    b .

// LowerEL (A32)
.balign 0x80
    b .
.balign 0x80
    b .
.balign 0x80
    b .
.balign 0x80
    b .

