/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef COURBET_PON_H
#define COURBET_PON_H

/* PM6150 PON Gen2. Only single, latched sources count as a cold start.
 * A warm reset can leave the preceding cold start in PON_REASON1.
 */
static inline const char *courbet_boot_source(int reason, int warm)
{
	if (warm < 0 || reason < 0)
		return "unknown";
	if (warm)
		return "reset";

	switch (reason) {
	case 0x80: /* KPDPWR_N */
		return "button";
	case 0x10: /* USB_CHG */
	case 0x08: /* DC_CHG */
		return "charger";
	case 0x01: /* HARD_RESET */
		return "reset";
	default:
		/* CBLPWR and PON1 need board-specific confirmation. */
		return "unknown";
	}
}

#endif
