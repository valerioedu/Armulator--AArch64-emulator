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
    mov x0, #0x09000000
    ldrb w2, [x0]
    strb w2, [x0]
    b done

msg:
    .asciz "Hello World!\n"
