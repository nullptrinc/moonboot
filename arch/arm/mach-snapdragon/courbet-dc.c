// SPDX-License-Identifier: GPL-2.0+
/* Opt-in SM7150 CPU0 power-collapse experiment, before MoonBoot UI. */
#include <blk.h>
#include <command.h>
#include <dm.h>
#include <dm/uclass.h>
#include <env.h>
#include <part.h>
#include <power/pmic.h>
#include <time.h>
#include <video.h>
#include <asm/cache.h>
#include <asm/io.h>
#include <asm/system.h>
#include <linux/arm-smccc.h>
#include <linux/delay.h>
#include <linux/iopoll.h>
#include <linux/psci.h>
#include <u-boot/crc.h>
#include "courbet-deepcharge.h"
#ifdef CONFIG_COURBET_DC_TRACE
#include "courbet-trace.h"
#endif

#define RD(reg) ({ u64 _r; asm volatile("mrs %0, " #reg : "=r" (_r)); _r; })
#define WR(reg, v) asm volatile("msr " #reg ", %0; isb" :: "r" ((u64)(v)) : "memory")
#define DIST 0x17a00000UL
#define REDIST 0x17a60000UL
#define PDC 0xb220000UL
/* PDC pin 1 -> SPI 481 -> INTID 513. */
#define ID 513
#define GICBIT BIT(ID % 32)
#define BANK(reg) (DIST + (reg) + 4 * (ID / 32))
#define ROUTE (DIST + 0x6000 + 8 * ID)
#define PRIO (DIST + 0x400 + ID)
#define CONFIG_REG (DIST + 0xc00 + 4 * (ID / 16))
#define PIC(n) (0xc600100UL + 0x10000UL * (n))
#define IRQ_KEY BIT(0)
#define IRQ_USB BIT(4)
#define MARKER_GUID "39df66cd-e519-47ec-b76b-28618bf1d093"

extern int courbet_cpu_suspend(void);

struct dc_irq {
	u32 base, mask, apid, acc;
	int type, high, low, enabled;
};

struct dc_gic {
	u32 ctl, config, pin, bank, waker, group;
	u64 route, pmr, grp, daif;
	u8 priority;
};

static bool consume_intent(void)
{
	struct blk_desc *blk = blk_get_dev("scsi", 0);
	struct disk_partition part;
	static u8 record[4096] __aligned(ARCH_DMA_MINALIGN);
	lbaint_t lba;
	u32 crc;

	if (!blk || blk->blksz != sizeof(record) ||
	    part_get_info_by_name(blk, "lunar_misc", &part) < 0 ||
	    strcasecmp(part.uuid, MARKER_GUID) || part.size != 256)
		return false;
	lba = part.start + part.size - 1;
	if (blk_dread(blk, lba, 1, record) != 1 ||
	    memcmp(record, "LUNARDC1", 8) || memchr_inv(record + 12, 0, sizeof(record) - 12))
		return false;
	memcpy(&crc, record + 8, 4);
	if (crc != crc32(0, record, 8))
		return false;
	memset(record, 0, sizeof(record));
	if (blk_dwrite(blk, lba, 1, record) != 1)
		return false;
	memset(record, 0xff, sizeof(record));
	return blk_dread(blk, lba, 1, record) == 1 && !memchr_inv(record, 0, sizeof(record));
}

static int dc_black(void)
{
	struct udevice *dev;
	struct video_priv *v;

	if (uclass_first_device_err(UCLASS_VIDEO, &dev))
		return -ENODEV;
	v = dev_get_uclass_priv(dev);
	if (v->xsize != 1080 || v->ysize != 2400 || v->bpix != VIDEO_BPP32 ||
	    !v->fb || v->line_length != 4320)
		return -EINVAL;
	memset(v->fb, 0, v->line_length * v->ysize);
	video_damage(dev, 0, 0, v->xsize, v->ysize);
	return video_sync(dev, true);
}

static int dc_ack(struct udevice *p, const struct dc_irq *irq)
{
	writel(irq->mask, PIC(irq->apid) + 8);
	return pmic_reg_write(p, irq->base + 0x14, irq->mask);
}

static int dc_save(struct udevice *p, struct dc_irq *irq)
{
	u32 a = irq->apid, b = irq->base;

	/* Verify live v5 mapping, IRQ ownership and EE0 write ownership. */
	if ((readl(0xc440900UL + a * 4) & 0x10fff00) != (BIT(24) | b) ||
	    (readl(0xc40a700UL + a * 4) & 7))
		return -ENODEV;
	irq->acc = readl(PIC(a));
	irq->type = pmic_reg_read(p, b + 0x11);
	irq->high = pmic_reg_read(p, b + 0x12);
	irq->low = pmic_reg_read(p, b + 0x13);
	irq->enabled = pmic_reg_read(p, b + 0x15);
	return (irq->type | irq->high | irq->low | irq->enabled) < 0 ? -EIO : 0;
}

static int dc_configure(struct udevice *p, const struct dc_irq *irq, bool arm)
{
	u32 b = irq->base, m = irq->mask;
	int ret;

	ret = pmic_reg_write(p, b + 0x16, m);
	ret |= pmic_clrsetbits(p, b + 0x11, m, arm ? m : irq->type & m);
	ret |= pmic_clrsetbits(p, b + 0x12, m, arm ? m : irq->high & m);
	ret |= pmic_clrsetbits(p, b + 0x13, m, arm ? m : irq->low & m);
	ret |= dc_ack(p, irq);
	writel(arm ? 1 : irq->acc, PIC(irq->apid));
	if (!ret && (arm || (irq->enabled & m)))
		ret = pmic_reg_write(p, b + 0x15, m);
	if (!ret && arm) {
		int enabled = pmic_reg_read(p, b + 0x15);

		if (enabled < 0 || !(enabled & m))
			ret = -EIO;
	}
	return ret;
}

/* DAIF.I stays masked. A pending group 1 interrupt wakes the PE without
 * vectoring into U-Boot. Clear the PMIC latch before the GIC pending bit.
 */
static int dc_cpuif(void)
{
	u32 v;

	clrbits_le32(REDIST + 0x14, BIT(1));
	if (readl_poll_timeout(REDIST + 0x14, v, !(v & BIT(2)), 10000))
		return -ETIMEDOUT;
	WR(S3_0_C12_C12_5, 1); /* ICC_SRE_EL1 */
	WR(S3_0_C4_C6_0, 0xff); /* ICC_PMR_EL1 */
	WR(S3_0_C12_C12_7, 1); /* ICC_IGRPEN1_EL1 */
	return 0;
}

static int dc_gic_arm(struct dc_gic *s)
{
	u32 ver = readl(PDC + 0x1000);

	s->daif = RD(daif);
	asm volatile("msr daifset, #2; isb" ::: "memory");
	s->pmr = RD(S3_0_C4_C6_0);
	s->grp = RD(S3_0_C12_C12_7);
	s->ctl = readl(DIST);
	s->group = readl(BANK(0x80));
	s->config = readl(CONFIG_REG);
	s->pin = readl(PDC + 0x114);
	s->bank = readl(PDC + 0x10);
	s->waker = readl(REDIST + 0x14);
	s->priority = readb(PRIO);
	s->route = readq(ROUTE);
	clrsetbits_le32(PDC + 0x114, 7, 4 | (ver >= 0x30200 ? 8 : 0));
	if (ver < 0x30200)
		setbits_le32(PDC + 0x10, BIT(1));
	setbits_le32(BANK(0x80), GICBIT);
	clrbits_le32(CONFIG_REG, BIT(2 * (ID % 16) + 1));
	writeq(0, ROUTE);
	writeb(0x80, PRIO);
	writel(GICBIT, BANK(0x280));
	setbits_le32(DIST, BIT(1));
	writel(GICBIT, BANK(0x100));
	asm volatile("dsb sy; isb" ::: "memory");
	if (!(readl(BANK(0x100)) & GICBIT) || !(readl(DIST) & BIT(1)))
		return -EIO;
	return dc_cpuif();
}

static void dc_gic_restore(const struct dc_gic *s)
{
	u32 v;

	writel(GICBIT, BANK(0x180));
	readl_poll_timeout(DIST, v, !(v & BIT(31)), 10000);
	writel(GICBIT, BANK(0x280));
	writeb(s->priority, PRIO);
	writeq(s->route, ROUTE);
	writel(s->config, CONFIG_REG);
	writel(s->group, BANK(0x80));
	writel(s->ctl, DIST);
	writel(s->pin, PDC + 0x114);
	if (readl(PDC + 0x1000) < 0x30200)
		writel(s->bank, PDC + 0x10);
	WR(S3_0_C12_C12_7, s->grp);
	WR(S3_0_C4_C6_0, s->pmr);
	if (s->waker & BIT(1))
		setbits_le32(REDIST + 0x14, BIT(1));
	WR(daif, s->daif);
}

/* The local architectural timer stops in this power state. Use the
 * APSS watchdog bark (SPI 0), leaving the bite and enable unchanged.
 * If a resume fails the original watchdog still resets the machine.
 */
#define WDT 0x17c10000UL
#define BARK_BIT BIT(0)
struct dc_bark {
	u32 config, bark;
	u64 route;
	u8 priority;
	bool armed;
};

static void dc_service(const struct dc_bark *w)
{
	if (!w->armed)
		return;
	writel(1, WDT + 4);
	writel(BARK_BIT, DIST + 0x284);
}

static int dc_bark_arm(struct dc_bark *w)
{
	u32 bite;

	if (!(readl(WDT + 8) & 1))
		return -ENODEV;
	bite = readl(WDT + 0x14);
	if (bite < 32768 * 4 || bite > 32768 * 120 ||
	    (readl(DIST + 0x104) & BARK_BIT))
		return -EINVAL;
	w->config = readl(DIST + 0xc08);
	w->route = readq(DIST + 0x6100);
	w->priority = readb(DIST + 0x420);
	w->bark = readl(WDT + 0x10);
	w->armed = true;
	dc_service(w);
	setbits_le32(DIST + 0xc08, BIT(1));
	writeq(0, DIST + 0x6100);
	writeb(0x80, DIST + 0x420);
	writel(BARK_BIT, DIST + 0x104);
	writel(bite / 2, WDT + 0x10);
	if (readl(WDT + 0x10) != bite / 2 || !(readl(DIST + 0x104) & BARK_BIT))
		return -EIO;
	return 0;
}

static void dc_bark_restore(const struct dc_bark *w)
{
	u32 val;

	if (!w->armed)
		return;
	dc_service(w);
	writel(w->bark, WDT + 0x10);
	writel(BARK_BIT, DIST + 0x184);
	readl_poll_timeout(DIST, val, !(val & BIT(31)), 10000);
	writeb(w->priority, DIST + 0x420);
	writeq(w->route, DIST + 0x6100);
	writel(w->config, DIST + 0xc08);
}

static int dc_idle(void)
{
	int ret;

	/* PSCI powerdown may lose the CPU interface and translation state. */
	dcache_disable();
	ret = courbet_cpu_suspend();
	dcache_enable();
	if (ret < 0)
		return ret;
	return dc_cpuif() ? -EIO : ret;
}

static int dc_off(struct udevice *p)
{
	int ctl = pmic_reg_read(p, 0x85a);
	int en = pmic_reg_read(p, 0x85b);
	int usb;

	if (ctl < 0 || en < 0 || !(en & BIT(7)))
		return -EIO;
	if (pmic_reg_write(p, 0x85b, en & ~BIT(7)))
		return -EIO;
	udelay(500);
	if (!pmic_reg_write(p, 0x85a, (ctl & ~15) | 4) &&
	    !pmic_reg_write(p, 0x85b, en)) {
		udelay(500);
		usb = pmic_reg_read(p, 0x1310);
		if (usb >= 0 && !(usb & IRQ_USB) &&
		    pmic_reg_read(p, 0x85a) == ((ctl & ~15) | 4) &&
		    pmic_reg_read(p, 0x85b) == en)
			psci_sys_poweroff();
	}
	/* A replug or returned PSCI call must never become a visible boot. */
	pmic_reg_write(p, 0x85b, en & ~BIT(7));
	udelay(500);
	pmic_reg_write(p, 0x85a, ctl);
	pmic_reg_write(p, 0x85b, en);
	udelay(500);
	return -EIO;
}

static int dc_session(struct udevice *p)
{
	struct dc_irq key_irq = { .base = 0x800, .mask = IRQ_KEY, .apid = 0 };
	struct dc_irq usb_irq = { .base = 0x1300, .mask = IRQ_USB, .apid = 0 };
	struct courbet_dc_state state = {};
	struct courbet_dc_key key = {};
	struct dc_gic gic;
	struct dc_bark bark = {};
	struct arm_smccc_res res;
	int usb, power, ret, n, errors = 0;
	bool shallow = false;
	unsigned int resumes = 0, waits = 0, aborted = 0, off_errors = 0;

	if (RD(CurrentEL) != 4 || !(RD(SPSel) & 1) ||
	    (RD(mpidr_el1) & 0xff00ffffffULL))
		return -ENODEV;
	env_set("dc_result", "gic-preflight");
	if (!(RD(S3_0_C12_C12_5) & 1) || !(readl(DIST) & BIT(4)) ||
	    (readl(BANK(0x100)) & GICBIT))
		return -ENODEV;
	env_set("dc_result", "spmi-preflight");
	if (readl(0xc440000) != 0x50000000)
		return -ENODEV;

	/* Find both IRQ owners dynamically, independent of APID assignment. */
	n = readl(0xc440004) & 0x7ff;
	if (n < 1 || n > 512)
		return -ENODEV;
	for (int i = 0; i < n; i++) {
		u32 map = readl(0xc440900UL + 4 * i) & 0x10fff00;

		if (map == (BIT(24) | key_irq.base))
			key_irq.apid = i;
		if (map == (BIT(24) | usb_irq.base))
			usb_irq.apid = i;
	}
	if (dc_save(p, &key_irq) || dc_save(p, &usb_irq))
		return -EACCES;
	arm_smccc_smc(PSCI_1_0_FN_PSCI_FEATURES, PSCI_0_2_FN64_CPU_SUSPEND,
		      0, 0, 0, 0, 0, 0, &res);
	shallow = (int)res.a0 < 0 || !(res.a0 & PSCI_1_0_FEATURES_CPU_SUSPEND_PF_MASK);
	env_set("dc_result", "gic-arm");
	ret = dc_gic_arm(&gic);
	if (ret)
		goto restore;
	env_set("dc_result", "wdt-arm");
	ret = dc_bark_arm(&bark);
	if (ret)
		goto restore;
	env_set("dc_result", "pmic-arm");
	if (dc_configure(p, &key_irq, true) || dc_configure(p, &usb_irq, true)) {
		ret = -EIO;
		goto disarm;
	}

	env_set("dc_result", "pmic-io");
	for (;;) {
		dc_service(&bark);
		/* A new edge after acknowledgement remains pending through SMC. */
		ret = dc_ack(p, &key_irq) | dc_ack(p, &usb_irq);
		writel(GICBIT, BANK(0x280));
		asm volatile("dsb sy" ::: "memory");
		usb = pmic_reg_read(p, 0x1310);
		power = pmic_reg_read(p, 0x810);
		if (ret || usb < 0 || power < 0) {
			state.checking_detach = key.down = 0;
			if (++errors == 5) {
				ret = -EIO;
				break;
			}
			mdelay(20);
			continue;
		}
		errors = 0;
		switch (courbet_dc_step(&state, &key, get_timer(0), usb, power)) {
		case COURBET_DC_BOOT:
			ret = 0;
			goto disarm;
		case COURBET_DC_POWER_OFF:
			dc_off(p);
			if (++off_errors >= 3 && pmic_reg_read(p, 0x1310) == 0) {
				/* Keep the screen dark, let the unmodified bite recover. */
				for (;;)
					asm volatile("wfi");
			}
			state.checking_detach = 0;
			mdelay(25);
			continue;
		case COURBET_DC_RECHECK_DARK:
			mdelay(10);
			continue;
		case COURBET_DC_SLEEP:
			break;
		}
		if (key.down) {
			mdelay(10);
			continue;
		}
#ifdef CONFIG_COURBET_DC_TRACE
		courbet_trace_sample(p, resumes);
#endif
		if (shallow) {
			asm volatile("dsb sy; wfi; isb" ::: "memory");
			waits++;
		} else {
			int result = dc_idle();

			if (result > 0)
				resumes++;
			else if (!result)
				aborted++;
			else
				shallow = true;
		}
	}
disarm:
	dc_configure(p, &usb_irq, false);
	dc_configure(p, &key_irq, false);
restore:
	dc_bark_restore(&bark);
	dc_gic_restore(&gic);
	env_set_hex("dc_resumes", resumes);
	env_set_hex("dc_wfi", waits);
	env_set_hex("dc_aborted", aborted);
	if (!ret)
		env_set("dc_result", "power-key");
	return ret;
}

static int do_deepcharge(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	struct udevice *pmic;
	ofnode node;
	int ret;

	if (!of_machine_is_compatible("xiaomi,courbet") || !consume_intent() ||
	    env_get_hex("lunar_pon_reason", 0) != 0x10 ||
	    env_get_hex("lunar_warm_reason", 1) != 0)
		return CMD_RET_FAILURE;
	env_set("dc_result", "pmic-id");
	node = ofnode_path("/soc@0/spmi@c440000/pmic@0");
	if (!ofnode_valid(node) ||
	    uclass_get_device_by_ofnode(UCLASS_PMIC, node, &pmic) ||
	    pmic_reg_read(pmic, 0x805) != 4 || pmic_reg_read(pmic, 0x105) != 0x28)
		return CMD_RET_FAILURE;
	env_set("dc_result", "video");
	if (dc_black())
		return CMD_RET_FAILURE;
	env_set("dc_result", "cpu-preflight");
	ret = dc_session(pmic);
	if (ret)
		printf("DeepCharge unavailable (%d)\n", ret);
	return ret ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
}

U_BOOT_CMD(deepcharge, 1, 0, do_deepcharge,
	   "consume courbet shutdown intent and wait for Power or USB removal", "");
