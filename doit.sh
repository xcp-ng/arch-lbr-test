#!/bin/sh
set -e
count=$$(($$(cat /sys/kernel/arch_lbr_test/test) - 1))
for i in $$(seq 0 $$count)
do
        echo $$i | sudo tee /sys/kernel/arch_lbr_test/test
done
