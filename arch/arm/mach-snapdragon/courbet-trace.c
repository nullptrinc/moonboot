// SPDX-License-Identifier: GPL-2.0+
/* Diagnostic samples before sleep and on service wakes, PM6150 only. */
#include <dm.h>
#include <fdt_support.h>
#include <linux/delay.h>
#include <power/pmic.h>
#include <time.h>
#include "courbet-trace.h"

static fdt32_t samples[32][12];
static unsigned int count;

static int word_read(struct udevice *p, int reg)
{
	for (int n = 0; n < 3; n++) {
		int hi = pmic_reg_read(p, reg + 1);
		int lo = pmic_reg_read(p, reg);

		if (hi >= 0 && lo >= 0 && hi == pmic_reg_read(p, reg + 1))
			return (hi << 8) | lo;
	}
	return -EIO;
}

/* ADC5_USR. Save configuration, request a single absolute conversion,
 * poll EOC and restore settings. Never change charger controls.
 */
static int adc5_sample(struct udevice *p, int channel)
{
	int orig[5], cfg[5], status, result = -EIO;
	static bool failed;

	if (failed)
		return -EIO;
	status = pmic_reg_read(p, 0x3108);
	if (status < 0 || (status & BIT(1)))
		return -EBUSY;
	for (int i = 0; i < 5; i++) {
		orig[i] = pmic_reg_read(p, 0x3142 + i);
		if (orig[i] < 0)
			return -EIO;
	}
	cfg[0] = (orig[0] & ~0x7c) | 0x20;
	cfg[1] = orig[1] & ~0x87;
	cfg[2] = channel;
	cfg[3] = (orig[3] & ~0xf) | 1;
	cfg[4] = orig[4] | BIT(7);
	for (int i = 0; i < 5; i++)
		if (pmic_reg_write(p, 0x3142 + i, cfg[i]))
			goto restore;
	if (pmic_reg_write(p, 0x3147, BIT(7)))
		goto restore;
	for (int i = 0; i < 40; i++) {
		udelay(300);
		status = pmic_reg_read(p, 0x3108);
		if (status < 0 || (status & BIT(7)))
			break;
		if ((status & 3) == 1) {
			result = word_read(p, 0x3150);
			break;
		}
	}
restore:
	for (int i = 0; i < 5; i++)
		if (pmic_reg_write(p, 0x3142 + i, orig[i]))
			failed = true;
	return failed ? -EIO : result;
}

void courbet_trace_sample(struct udevice *p, unsigned int resumes)
{
	static unsigned int last;
	fdt32_t *r;

	if (count >= ARRAY_SIZE(samples) || (count && resumes == last))
		return;
	last = resumes;
	r = samples[count++];
	r[0] = cpu_to_fdt32(get_timer(0));
	r[1] = cpu_to_fdt32(resumes);
	r[2] = cpu_to_fdt32(pmic_reg_read(p, 0x4805));
	r[3] = cpu_to_fdt32(word_read(p, 0x4880));
	r[4] = cpu_to_fdt32(word_read(p, 0x4882));
	r[5] = cpu_to_fdt32(word_read(p, 0x48c0));
	r[6] = cpu_to_fdt32(word_read(p, 0x48c2));
	r[7] = cpu_to_fdt32(pmic_reg_read(p, 0x1006));
	r[8] = cpu_to_fdt32(pmic_reg_read(p, 0x1042));
	r[9] = cpu_to_fdt32(pmic_reg_read(p, 0x1370));
	r[10] = cpu_to_fdt32(adc5_sample(p, 7));
	r[11] = cpu_to_fdt32(adc5_sample(p, 8));
}

void courbet_trace_export(void *blob, int chosen)
{
	if (count)
		fdt_setprop(blob, chosen, "lunar,dc-trace-v1", samples,
			    count * sizeof(samples[0]));
}
