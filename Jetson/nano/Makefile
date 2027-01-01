# Builds ds3231.ko out of the kernel tree: make KDIR=<kernel build directory> ARCH=arm64 CROSS_COMPILE=<prefix>
KDIR ?= /lib/modules/$(shell uname -r)/build

obj-m := ds3231.o

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules
clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
