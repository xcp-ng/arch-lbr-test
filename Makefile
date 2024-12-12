ifneq ($(KERNELRELEASE),)
obj-m := arch_lbr_test.o
ccflags-y := -I$(src)/include
arch_lbr_test-y := main.o sysfs.o test.o utils.o
else
# Called from external kernel module build

KDIR ?= /lib/modules/`uname -r`/build
INSTALL_HDR_PATH ?= /usr/local

default:
	$(MAKE) -C $(KDIR) M=$$PWD

test:
	-@sudo rmmod arch_lbr_test 2>/dev/null
	@sudo insmod arch_lbr_test.ko
	/bin/sh -c 'count=$$(($$(cat /sys/kernel/arch_lbr_test/test) - 1)); for i in $$(seq 0 $$count); do echo $$i | sudo tee /sys/kernel/arch_lbr_test/test; done'
	@sudo rmmod arch_lbr_test

clean:
	$(RM) *.ko *.mod *.mod.[co] *.cmd .*.cmd

endif
