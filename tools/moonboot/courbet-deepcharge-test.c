// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include "courbet-deepcharge.h"

int main(void)
{
	struct courbet_dc_state s = { 0 };

	for (int status = 0; status < 256; status++) {
		s.checking_detach = 0;
		if (status & 16) {
			assert(courbet_dc_sample(&s, 0, status, 0) == COURBET_DC_SLEEP);
			assert(courbet_dc_sample(&s, 1, status, 1) == COURBET_DC_BOOT);
		} else {
			assert(courbet_dc_sample(&s, 0, status, 1) == COURBET_DC_RECHECK_DARK);
			assert(courbet_dc_sample(&s, 249, status, 0) == COURBET_DC_RECHECK_DARK);
			assert(courbet_dc_sample(&s, 250, status, 1) == COURBET_DC_POWER_OFF);
		}
	}
	assert(courbet_dc_sample(&s, 300, 0, 0) == COURBET_DC_RECHECK_DARK);
	assert(courbet_dc_sample(&s, 490, 16, 0) == COURBET_DC_SLEEP);
	assert(courbet_dc_sample(&s, 600, 0, 0) == COURBET_DC_RECHECK_DARK);
	assert(courbet_dc_sample(&s, 900, -5, 1) == COURBET_DC_RECHECK_DARK);
	assert(courbet_dc_sample(&s, 901, 0, 0) == COURBET_DC_RECHECK_DARK);
	assert(courbet_dc_sample(&s, 1000, 16, -1) == COURBET_DC_SLEEP);
	assert(courbet_dc_sample(&s, ULONG_MAX - 100, 0, 0) == COURBET_DC_RECHECK_DARK);
	assert(courbet_dc_sample(&s, 149, 0, 0) == COURBET_DC_POWER_OFF);
	struct courbet_dc_key k = {};

	assert(courbet_dc_step(&s, &k, 0, 16, 1) == COURBET_DC_SLEEP);
	assert(courbet_dc_step(&s, &k, 1199, 16, 1) == COURBET_DC_SLEEP);
	assert(courbet_dc_step(&s, &k, 1200, 16, 0) == COURBET_DC_SLEEP);
	assert(courbet_dc_step(&s, &k, 1300, 16, 1) == COURBET_DC_SLEEP);
	assert(courbet_dc_step(&s, &k, 2500, 16, 1) == COURBET_DC_BOOT);
	assert(courbet_dc_step(&s, &k, 2501, 0, 1) == COURBET_DC_RECHECK_DARK);
	assert(courbet_dc_step(&s, &k, 2751, 0, 1) == COURBET_DC_POWER_OFF);
	assert(courbet_dc_step(&s, &k, 2800, 16, 1) == COURBET_DC_SLEEP);
	assert(courbet_dc_step(&s, &k, 3999, 16, -1) == COURBET_DC_SLEEP);
	assert(courbet_dc_step(&s, &k, 4000, 16, 1) == COURBET_DC_SLEEP);
	assert(courbet_dc_step(&s, &k, 5200, 16, 1) == COURBET_DC_BOOT);
	puts("DeepCharge policy passed");
}
