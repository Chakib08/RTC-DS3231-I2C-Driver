/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * DS3231 register map, from common/doc/DS3231.pdf:
 * Figure 1 "Timekeeping Registers" (page 11), "Control Register (0Eh)" (page 13),
 * "Status Register (0Fh)" (page 14) and "Temperature Registers (11h-12h)" (page 15)
 */
#ifndef _DS3231_H
#define _DS3231_H

#include <linux/bitops.h>

/* Time registers, in BCD */
#define DS3231_REG_SECONDS	0x00
#define DS3231_REG_MINUTES	0x01
#define DS3231_REG_HOURS	0x02
#define DS3231_REG_DAY		0x03	/* day of the week, 1-7 */
#define DS3231_REG_DATE		0x04	/* day of the month */
#define DS3231_REG_MONTH	0x05
#define DS3231_REG_YEAR		0x06
#define DS3231_TIME_REGS	7

#define DS3231_REG_CONTROL	0x0e
#define DS3231_REG_STATUS	0x0f
#define DS3231_REG_TEMP_MSB	0x11
#define DS3231_REG_TEMP_LSB	0x12

#define DS3231_MASK_SECONDS	0x7f
#define DS3231_MASK_MINUTES	0x7f
#define DS3231_HOURS_12		BIT(6)	/* 1: 12-hour mode */
#define DS3231_HOURS_PM		BIT(5)	/* in 12-hour mode */
#define DS3231_MASK_HOURS_12	0x1f
#define DS3231_MASK_HOURS_24	0x3f
#define DS3231_MASK_DAY		0x07
#define DS3231_MASK_DATE	0x3f
#define DS3231_MASK_MONTH	0x1f	/* without the century bit */

#define DS3231_CONTROL_EOSC	BIT(7)	/* 1: the clock stops on battery power */
#define DS3231_STATUS_OSF	BIT(7)	/* 1: the oscillator was stopped, the time is not valid */

#endif
