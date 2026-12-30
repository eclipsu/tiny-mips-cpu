addi  $t0, $zero, 6
addi  $t1, $zero, 7
mult  $t0, $t1
mflo  $s0                   # expect 42
sub   $s1, $t1, $t0         # expect 1
sub   $s2, $t0, $t1         # expect -1 (0xffffffff)
addi  $s3, $zero, -6
mult  $s3, $t1
mflo  $s4                   # expect -42 (0xffffffd6)
mfhi  $s5                   # expect -1 (0xffffffff)
div   $s4, $t1
mflo  $s6                   # expect -6 (0xfffffffa)
