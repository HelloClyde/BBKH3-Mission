/* XBurst MXU1: RGB565 -> 0x00RRGGBB. O32 a0=aligned src, a1=dst,
 * a2 counts 4-pixel
 * blocks (>0). No calls or system services while XR16 is enabled.
 * Standard MIPS binutils lacks MXU mnemonics, so encode the fields here. */
.set noreorder
.section .text.mission_mxu,"ax",@progbits
.globl mission_mxu
.type mission_mxu,@function
.macro xrimm xr,word
    li $t1,\word
    .word 0x7009002f | (\xr << 6)
.endm
.macro ld xr,index
    .word 0x70800010 | (\index << 10) | (\xr << 6)
.endm
.macro st xr,index
    .word 0x70a00011 | (\index << 10) | (\xr << 6)
.endm
.macro shift op,a,d,b,c,amount
    .word 0x70000000 | \op | (\a << 6) | (\b << 10) | (\c << 14) | (\d << 18) | (\amount << 22)
.endm
.macro mask a,b
    .word 0x70140027 | (\a << 6) | (\a << 10) | (\b << 14)
.endm
.macro merge a,b
    .word 0x70180027 | (\a << 6) | (\a << 10) | (\b << 14)
.endm
.macro shuffle hi,lo,red,gb
    .word 0x7300003d | (\hi << 6) | (\red << 10) | (\gb << 14) | (\lo << 18)
.endm
.macro convert first,second
    ld 1,\first
    ld 2,\second
    /* Four 16-bit lanes, R in xr3/4 and GB in xr5/6. Replicate
       high bits into low bits, including the six-bit green channel. */
    shift 0x35,3,4,1,2,8
    shift 0x35,5,6,1,2,13
    mask 3,9
    mask 4,9
    merge 3,5
    merge 4,6
    shift 0x34,5,6,1,2,5
    shift 0x34,7,8,1,2,3
    mask 5,10
    mask 6,10
    mask 7,9
    mask 8,9
    merge 5,7
    merge 6,8
    shift 0x35,7,8,1,2,1
    shift 0x35,1,2,1,2,2
    mask 7,11
    mask 8,11
    mask 1,12
    mask 2,12
    merge 5,7
    merge 6,8
    merge 5,1
    merge 6,2
    shuffle 14,13,3,5
    shuffle 1,15,4,6
.endm
.macro begin_row
    .word 0x7008042e  /* S32M2I xr16,t0 */
    ori $t1,$t0,7
    .word 0x7009042f  /* S32I2M xr16,t1 */
    xrimm 9,0x00f800f8
    xrimm 10,0xfc00fc00
    xrimm 11,0x03000300
    xrimm 12,0x00070007
.endm
mission_mxu:
    begin_row
1:
    convert 0,1
    st 13,0
    st 14,1
    st 15,2
    st 1,3
    addiu $a0,$a0,8
    addiu $a2,$a2,-1
    bnez $a2,1b
    addiu $a1,$a1,16
    .word 0x7008042f
    jr $ra
    nop
.size mission_mxu,.-mission_mxu
