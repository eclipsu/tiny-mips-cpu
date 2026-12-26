        addi  $a0, $zero, 12        # n = 12
        addi  $v0, $zero, 1         # result = 1
        addi  $t0, $zero, 2
loop:
        slt   $t1, $a0, $t0         # is n < 2?
        bne   $t1, $zero, done      # yes: finished
        mult  $v0, $a0              # HI:LO = result * n
        mflo  $v0                   # result = low 32 bits
        addi  $a0, $a0, -1          # n = n - 1
        j     loop
done:
