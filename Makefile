ifneq ($(KERNELRELEASE),)
obj-m := arch_lbr_test.o
ccflags-y := -I$(src)/include
arch_lbr_test-y := main.o sysfs.o test.o utils.o
else
# Called from external kernel module build

KDIR ?= /lib/modules/`uname -r`/build
INSTALL_HDR_PATH ?= /usr/local
EXFUNC ?= memaccess

default:
	$(MAKE) -C $(KDIR) M=$$PWD

test:
	@sh -c "sudo rmmod arch_lbr_test 2>/dev/null || true"
	@sudo insmod arch_lbr_test.ko
	@echo $(EXFUNC) | sudo tee /sys/module/arch_lbr_test/parameters/exception_function
	-@./doit.sh
	@sudo rmmod arch_lbr_test

clean:
	$(MAKE) -C $(KDIR) M=$$PWD clean

endif
