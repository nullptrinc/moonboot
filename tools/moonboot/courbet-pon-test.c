// SPDX-License-Identifier: GPL-2.0+
/* Build with -I path/to/u-boot/arch/arm/mach-snapdragon */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "courbet-pon.h"

int main(void)
{
	for (int pon = 0; pon <= 255; ++pon) {
		const char *want = "unknown";
		if (pon == 128) want = "button";
		if (pon == 8 || pon == 16) want = "charger";
		if (pon == 1) want = "reset";
		assert(!strcmp(courbet_boot_source(pon, 0), want));
		for (int warm = 1; warm <= 255; ++warm)
			assert(!strcmp(courbet_boot_source(pon, warm), "reset"));
		assert(!strcmp(courbet_boot_source(pon, -1), "unknown"));
		assert(!strcmp(courbet_boot_source(-1, pon), "unknown"));
	}
	puts("PM6150 PON: all 65536 latch pairs and read failures passed");
}
