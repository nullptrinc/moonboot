/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef COURBET_DEEPCHARGE_H
#define COURBET_DEEPCHARGE_H

/* Policy for an already admitted USB DeepCharge session, before splash.
 * Caller owns wake routing, charging supervision and the final power action.
 */
enum courbet_dc_action {
	COURBET_DC_SLEEP,
	COURBET_DC_RECHECK_DARK,
	COURBET_DC_POWER_OFF,
	COURBET_DC_BOOT,
};

struct courbet_dc_state {
	unsigned long absent_since_ms;
	int checking_detach;
};

#define COURBET_DC_DETACH_MS 250UL

/* Sample USBIN_RT_STS after every wake, including during key debounce.
 * power_held means a qualified long press, not a raw key IRQ.
 */
static inline enum courbet_dc_action
courbet_dc_sample(struct courbet_dc_state *s, unsigned long now_ms,
		  int usb_rt_sts, int power_held)
{
	if (usb_rt_sts < 0 || usb_rt_sts > 255) {
		s->checking_detach = 0;
		return COURBET_DC_RECHECK_DARK;
	}

	if (!(usb_rt_sts & (1U << 4))) {
		if (!s->checking_detach) {
			s->absent_since_ms = now_ms;
			s->checking_detach = 1;
		}
		if (now_ms - s->absent_since_ms >= COURBET_DC_DETACH_MS)
			return COURBET_DC_POWER_OFF;
		return COURBET_DC_RECHECK_DARK;
	}

	s->checking_detach = 0;
	return power_held > 0 ? COURBET_DC_BOOT : COURBET_DC_SLEEP;
}

#define COURBET_DC_HOLD_MS 1200UL

struct courbet_dc_key {
	unsigned long since;
	int down;
};

static inline enum courbet_dc_action
courbet_dc_step(struct courbet_dc_state *s, struct courbet_dc_key *key,
		unsigned long now, int usb, int power)
{
	int valid = usb >= 0 && usb <= 255 && (usb & 16) && power >= 0;

	if (!valid || !(power & 1)) {
		key->down = 0;
	} else if (!key->down) {
		key->down = 1;
		key->since = now;
	}
	return courbet_dc_sample(s, now, usb,
				 key->down && now - key->since >= COURBET_DC_HOLD_MS);
}

#endif
