# 2x + y - z = 8,  -3x - y + 2z = -11,  -2x + y + 2z = -3
        addi  $s7, $zero, 1024
        # col x
        addi  $t0, $zero, 2
        sw    $t0, 0($s7)
        addi  $t0, $zero, -3
        sw    $t0, 4($s7)
        addi  $t0, $zero, -2
        sw    $t0, 8($s7)
        # col y
        addi  $t0, $zero, 1
        sw    $t0, 12($s7)
        addi  $t0, $zero, -1
        sw    $t0, 16($s7)
        addi  $t0, $zero, 1
        sw    $t0, 20($s7)
        # col z
        addi  $t0, $zero, -1
        sw    $t0, 24($s7)
        addi  $t0, $zero, 2
        sw    $t0, 28($s7)
        addi  $t0, $zero, 2
        sw    $t0, 32($s7)
        # b
        addi  $t0, $zero, 8
        sw    $t0, 36($s7)
        addi  $t0, $zero, -11
        sw    $t0, 40($s7)
        addi  $t0, $zero, -3
        sw    $t0, 44($s7)

        addi  $a0, $s7, 0           # D
        addi  $a1, $s7, 12
        addi  $a2, $s7, 24
        jal   det3
        add   $s3, $v0, $zero
        beq   $s3, $zero, end       # no unique solution

        addi  $a0, $s7, 36          # x = Dx / D
        addi  $a1, $s7, 12
        addi  $a2, $s7, 24
        jal   det3
        div   $v0, $s3
        mflo  $s0

        addi  $a0, $s7, 0           # y = Dy / D
        addi  $a1, $s7, 36
        addi  $a2, $s7, 24
        jal   det3
        div   $v0, $s3
        mflo  $s1

        addi  $a0, $s7, 0           # z = Dz / D
        addi  $a1, $s7, 12
        addi  $a2, $s7, 36
        jal   det3
        div   $v0, $s3
        mflo  $s2
        j     end

# det of columns at $a0, $a1, $a2
det3:
        addi  $v0, $zero, 0

        lw    $t0, 4($a1)
        lw    $t1, 8($a2)
        lw    $t2, 8($a1)
        lw    $t3, 4($a2)
        lw    $t4, 0($a0)
        mult  $t0, $t1
        mflo  $t5
        mult  $t2, $t3
        mflo  $t6
        sub   $t5, $t5, $t6
        mult  $t4, $t5
        mflo  $t5
        add   $v0, $v0, $t5

        lw    $t0, 8($a1)
        lw    $t1, 0($a2)
        lw    $t2, 0($a1)
        lw    $t3, 8($a2)
        lw    $t4, 4($a0)
        mult  $t0, $t1
        mflo  $t5
        mult  $t2, $t3
        mflo  $t6
        sub   $t5, $t5, $t6
        mult  $t4, $t5
        mflo  $t5
        add   $v0, $v0, $t5

        lw    $t0, 0($a1)
        lw    $t1, 4($a2)
        lw    $t2, 4($a1)
        lw    $t3, 0($a2)
        lw    $t4, 8($a0)
        mult  $t0, $t1
        mflo  $t5
        mult  $t2, $t3
        mflo  $t6
        sub   $t5, $t5, $t6
        mult  $t4, $t5
        mflo  $t5
        add   $v0, $v0, $t5

        jr    $ra

end:
