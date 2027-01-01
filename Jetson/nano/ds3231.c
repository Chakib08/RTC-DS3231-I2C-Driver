// SPDX-License-Identifier: GPL-2.0-only
/*
 * DS3231 I2C Real Time Clock driver
 *
 * The time is kept in UTC, for the years 2000 to 2099. The temperature sensor is available through hwmon.
 * The alarms are not supported: they need the INT/SQW pin of the chip wired to a GPIO.
 */

#include <linux/bcd.h>
#include <linux/hwmon.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/rtc.h>

#include "ds3231.h"

/**
 * struct ds3231 - driver data of one DS3231
 * @regmap: register access over I2C
 * @rtc: the device registered in the RTC subsystem
 */
struct ds3231 {
	struct regmap *regmap;
	struct rtc_device *rtc;
};

/* No cache: the chip itself changes the time, status and temperature registers */
static const struct regmap_config ds3231_regmap_config = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = DS3231_REG_TEMP_LSB,
};

static int ds3231_read_time(struct device *dev, struct rtc_time *tm)
{
	struct ds3231 *priv = dev_get_drvdata(dev);
	u8 regs[DS3231_TIME_REGS];
	unsigned int status;
	int err;

	err = regmap_read(priv->regmap, DS3231_REG_STATUS, &status);
	if (err)
		return err;

	/* The clock was never set, or it lost both its supply and its battery */
	if (status & DS3231_STATUS_OSF)
		return -EINVAL;

	/* One transfer: the chip latches the time at its start, so the seconds cannot roll over in between */
	err = regmap_bulk_read(priv->regmap, DS3231_REG_SECONDS, regs, sizeof(regs));
	if (err)
		return err;

	tm->tm_sec = bcd2bin(regs[DS3231_REG_SECONDS] & DS3231_MASK_SECONDS);
	tm->tm_min = bcd2bin(regs[DS3231_REG_MINUTES] & DS3231_MASK_MINUTES);

	if (regs[DS3231_REG_HOURS] & DS3231_HOURS_12) {
		/* 12 AM is hour 0 and 12 PM is hour 12 */
		tm->tm_hour = bcd2bin(regs[DS3231_REG_HOURS] & DS3231_MASK_HOURS_12) % 12;
		if (regs[DS3231_REG_HOURS] & DS3231_HOURS_PM)
			tm->tm_hour += 12;
	} else {
		tm->tm_hour = bcd2bin(regs[DS3231_REG_HOURS] & DS3231_MASK_HOURS_24);
	}

	tm->tm_wday = (regs[DS3231_REG_DAY] & DS3231_MASK_DAY) - 1;
	tm->tm_mday = bcd2bin(regs[DS3231_REG_DATE] & DS3231_MASK_DATE);
	tm->tm_mon = bcd2bin(regs[DS3231_REG_MONTH] & DS3231_MASK_MONTH) - 1;
	tm->tm_year = bcd2bin(regs[DS3231_REG_YEAR]) + 100;

	return rtc_valid_tm(tm);
}

static int ds3231_set_time(struct device *dev, struct rtc_time *tm)
{
	struct ds3231 *priv = dev_get_drvdata(dev);
	u8 regs[DS3231_TIME_REGS];
	int err;

	/* struct rtc_time counts the years from 1900 */
	if (tm->tm_year < 100 || tm->tm_year > 199)
		return -EINVAL;

	regs[DS3231_REG_SECONDS] = bin2bcd(tm->tm_sec);
	regs[DS3231_REG_MINUTES] = bin2bcd(tm->tm_min);
	regs[DS3231_REG_HOURS] = bin2bcd(tm->tm_hour);	/* bit 6 clear: 24-hour mode */
	regs[DS3231_REG_DAY] = tm->tm_wday + 1;
	regs[DS3231_REG_DATE] = bin2bcd(tm->tm_mday);
	regs[DS3231_REG_MONTH] = bin2bcd(tm->tm_mon + 1);
	regs[DS3231_REG_YEAR] = bin2bcd(tm->tm_year - 100);

	err = regmap_bulk_write(priv->regmap, DS3231_REG_SECONDS, regs, sizeof(regs));
	if (err)
		return err;

	/* The time is valid from now on */
	return regmap_update_bits(priv->regmap, DS3231_REG_STATUS, DS3231_STATUS_OSF, 0);
}

static const struct rtc_class_ops ds3231_rtc_ops = {
	.read_time = ds3231_read_time,
	.set_time = ds3231_set_time,
};

static umode_t ds3231_hwmon_is_visible(const void *data, enum hwmon_sensor_types type, u32 attr, int channel)
{
	return 0444;
}

static int ds3231_hwmon_read(struct device *dev, enum hwmon_sensor_types type, u32 attr, int channel, long *val)
{
	struct ds3231 *priv = dev_get_drvdata(dev);
	u8 regs[2];
	int err;

	err = regmap_bulk_read(priv->regmap, DS3231_REG_TEMP_MSB, regs, sizeof(regs));
	if (err)
		return err;

	/* 10-bit two's complement, left aligned, in steps of 0.25 degrees */
	*val = ((s16)(regs[0] << 8 | regs[1]) >> 6) * 250;
	return 0;
}

static const u32 ds3231_hwmon_temp_config[] = { HWMON_T_INPUT, 0 };

static const struct hwmon_channel_info ds3231_hwmon_temp = {
	.type = hwmon_temp,
	.config = ds3231_hwmon_temp_config,
};

static const struct hwmon_channel_info *ds3231_hwmon_info[] = { &ds3231_hwmon_temp, NULL };

static const struct hwmon_ops ds3231_hwmon_ops = {
	.is_visible = ds3231_hwmon_is_visible,
	.read = ds3231_hwmon_read,
};

static const struct hwmon_chip_info ds3231_hwmon_chip_info = {
	.ops = &ds3231_hwmon_ops,
	.info = ds3231_hwmon_info,
};

static int ds3231_probe(struct i2c_client *client, const struct i2c_device_id *id)
{
	struct device *dev = &client->dev;
	struct device *hwmon;
	struct ds3231 *priv;
	unsigned int status;
	int err;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	priv->regmap = devm_regmap_init_i2c(client, &ds3231_regmap_config);
	if (IS_ERR(priv->regmap))
		return PTR_ERR(priv->regmap);

	/* The RTC core may call the operations as soon as the device is registered */
	i2c_set_clientdata(client, priv);

	err = regmap_read(priv->regmap, DS3231_REG_STATUS, &status);
	if (err) {
		dev_err(dev, "no answer from the chip: %d\n", err);
		return err;
	}
	if (status & DS3231_STATUS_OSF)
		dev_warn(dev, "the clock was stopped, set the time\n");

	/* Keep the clock running on the battery */
	err = regmap_update_bits(priv->regmap, DS3231_REG_CONTROL, DS3231_CONTROL_EOSC, 0);
	if (err)
		return err;

	priv->rtc = devm_rtc_device_register(dev, "ds3231", &ds3231_rtc_ops, THIS_MODULE);
	if (IS_ERR(priv->rtc))
		return PTR_ERR(priv->rtc);

	/* The clock is useful without its temperature sensor */
	if (IS_REACHABLE(CONFIG_HWMON)) {
		hwmon = devm_hwmon_device_register_with_info(dev, "ds3231", priv, &ds3231_hwmon_chip_info, NULL);
		if (IS_ERR(hwmon))
			dev_warn(dev, "no temperature sensor: %ld\n", PTR_ERR(hwmon));
	}

	return 0;
}

static const struct of_device_id ds3231_of_match[] = {
	{ .compatible = "maxim,ds3231" },
	{ }
};
MODULE_DEVICE_TABLE(of, ds3231_of_match);

static const struct i2c_device_id ds3231_id[] = {
	{ "ds3231", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, ds3231_id);

static struct i2c_driver ds3231_i2c_driver = {
	.driver = {
		.name = "ds3231",
		.of_match_table = of_match_ptr(ds3231_of_match),
	},
	.probe = ds3231_probe,
	.id_table = ds3231_id,
};
module_i2c_driver(ds3231_i2c_driver);

MODULE_DESCRIPTION("DS3231 real time clock driver");
MODULE_AUTHOR("Mohamed Lamine Kartobi");
MODULE_LICENSE("GPL v2");
