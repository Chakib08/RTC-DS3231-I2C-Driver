# RTC-DS3231-I2C-Driver

Drivers for the DS3231 I2C real time clock on embedded targets.

| Directory | Content |
|---|---|
| `Jetson/nano` | Linux kernel driver `ds3231`, for the 4.9 kernel of the Jetson Nano |
| `Arduino/ds3231` | I2C bus scan |
| `common/doc` | DS3231 datasheet |

## Jetson Nano driver

It registers the chip as an RTC device, and its temperature sensor through hwmon.

- The time is kept in UTC, for the years 2000 to 2099.
- After the clock was stopped (first use, or an empty battery) reading the time fails with `EINVAL` until the time is set.
- The alarms are not supported. They need the INT/SQW pin wired to a GPIO.

### Wiring

| DS3231 | Jetson Nano 40-pin header |
|---|---|
| VCC | 1 (3.3 V) |
| GND | 6 |
| SDA | 3 |
| SCL | 5 |

These pins are I2C bus 1. The device tree of Jetson Linux R32.7 already describes a `maxim,ds3231` at address 0x68 on it. On a kernel
without that entry, use `tegra210-porg-p3448-rtc-ds3231-a00.dtsi`.

### Build and use

As a module, with the headers of the running kernel, or with `KDIR`, `ARCH` and `CROSS_COMPILE` for a cross build:

```bash
cd Jetson/nano
make
insmod ds3231.ko
```

Do not use it together with the `rtc-ds1307` driver of the kernel, which handles the same chip.

```bash
hwclock --systohc --utc --rtc=/dev/rtc2     # system time to the chip
hwclock --show --utc --rtc=/dev/rtc2
cat /sys/class/rtc/rtc2/since_epoch
cat /sys/class/hwmon/hwmon*/temp1_input     # thousandths of a degree
```

The number of the device can differ: look for `ds3231` in `/sys/class/rtc/*/name`.

`system/` has a udev rule and systemd units. They name the device `/dev/rtc-ds3231`, set the system time from it at boot, and save
the network time in it once systemd-timesyncd has it.

The driver looks for the clock once. `ds3231-find.service` makes it try again when the clock did not answer at boot: enable it with
`systemctl enable ds3231-find`.

[meta-custom-jetson](https://github.com/Chakib08/meta-custom-jetson) adds all of this to a Yocto image, with the driver as a
kernel patch.
