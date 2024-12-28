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
	@sh -c "sudo rmmod arch_lbr_test 2>/dev/null || true"
	@sudo insmod arch_lbr_test.ko
	-@./doit.sh
	@sudo rmmod arch_lbr_test

clean:
	$(RM) *.ko *.mod *.mod.[co] *.cmd .*.cmd

endif
