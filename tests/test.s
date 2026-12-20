.global _start

.section .text
_start:
    mov x0, #0x09000000
    adr x2, msg

loop:
    ldrb w1, [x2]
    cmp w1, #0
    b.eq done
    strb w1, [x0]
    add x2, x2, #1
    b loop

done:
echo_loop:
    ldr  w1, [x0, #0x18]
    cmp  w1, #0x90
    b.eq echo_loop
    ldrb w1, [x0]
    strb w1, [x0]
    b    echo_loop

msg:
    .asciz "Hello World!\n"
