# sum 1..10 into $t1

        addi $t0, $zero, 10
        addi $t1, $zero, 0
loop:
        add  $t1, $t1, $t0
        addi $t0, $t0, -1
        bne  $t0, $zero, loop

        sw   $t1, 256($zero)
