// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2017 Rob Clark
 */

#include <dm.h>
#include <dm/read.h>
#include <asm/cache.h>
#include <asm/io.h>
#include <time.h>
#include <linux/delay.h>
#include <linux/iopoll.h>
#include <fdtdec.h>
#include <fdt_support.h>
#include <log.h>
#include <video.h>
#include <asm/global_data.h>

/* Courbet K9A: the PPS must match the native Linux 10-bpc, 8-bpp
 * DSC 1.1 configuration, including range-0 max QP = 8.
 * The four leading bytes are the Qualcomm long-packet DMA header.
 */
static const u8 courbet_pps_dma[] = {
	0x80, 0x00, 0x0a, 0xc0, 0x11, 0x00, 0x00, 0xab, 0x30, 0x80, 0x09, 0x60,
	0x04, 0x38, 0x00, 0x0c, 0x04, 0x38, 0x04, 0x38, 0x02, 0x00, 0x03, 0x1c,
	0x00, 0x20, 0x01, 0x7e, 0x00, 0x0f, 0x00, 0x0c, 0x08, 0xbb, 0x04, 0x3d,
	0x18, 0x00, 0x10, 0xf0, 0x07, 0x10, 0x20, 0x00, 0x06, 0x0f, 0x0f, 0x33,
	0x0e, 0x1c, 0x2a, 0x38, 0x46, 0x54, 0x62, 0x69, 0x70, 0x77, 0x79, 0x7b,
	0x7d, 0x7e, 0x02, 0x02, 0x22, 0x00, 0x2a, 0x40, 0x2a, 0xbe, 0x3a, 0xfc,
	0x3a, 0xfa, 0x3a, 0xf8, 0x3b, 0x38, 0x3b, 0x78, 0x3b, 0xb6, 0x4b, 0xf6,
	0x4c, 0x34, 0x4c, 0x74, 0x5c, 0x74, 0x8c, 0xf4, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static int courbet_panel_handoff(void)
{
	void *packet = (void *)0x9d000000;
	void __iomem *dsi = (void __iomem *)0x0ae94000;
	u32 ctrl = readl(dsi + 4);
	u32 status;
	int ret;

	/* Stop ABL autorefresh before resetting a possibly underflowed DSI
	 * command engine. The PHY and the panel power/reset state are retained.
	 */
	writel(0, (void __iomem *)0x0ae6bab4);
	mdelay(100);
	writel(ctrl & ~BIT(0), dsi + 4);
	writel(readl(dsi + 0x11c) | 0x23f, dsi + 0x11c);
	writel(1, dsi + 0x118);
	mdelay(10);
	writel(0, dsi + 0x118);
	writel(ctrl, dsi + 4);

	/* Scratch space is inside the control FDT's reserved 23-MiB splash
	 * region and below the controller's 32-bit command-DMA address limit.
	 */
	memcpy(packet, courbet_pps_dma, sizeof(courbet_pps_dma));
	flush_dcache_range(0x9d000000,
		ALIGN(0x9d000000 + sizeof(courbet_pps_dma), ARCH_DMA_MINALIGN));
	writel(0x14000000, dsi + 0x3c); /* DMA from memory, low power */
	writel(0x9d000000, dsi + 0x48);
	writel(sizeof(courbet_pps_dma), dsi + 0x4c);
	writel(1, dsi + 0x90);
	ret = readl_poll_sleep_timeout(dsi + 0x110, status,
				      status & BIT(0), 10, 200000);
	if (ret)
		return ret;

	writel(0x2880db, (void __iomem *)0x0ae81004);
	writel(0x2207, (void __iomem *)0x0ae81030);
	writel(0x80001004, dsi + 0x84); /* external TE, software DMA */
	writel(1, (void __iomem *)0x0ae02104); /* DSC0 shadow flush */
	writel(2, (void __iomem *)0x0ae02110); /* INTF1 shadow flush */
	writel(0x80420041, (void __iomem *)0x0ae02018);
	return 0;
}

struct simple_video_priv {
	bool courbet_command_mode;
};

/* Trigger the inherited command-mode pipeline only after a completed,
 * cache-flushed update. Empty periodic syncs must not restart DSC frames.
 */
static int simple_video_sync_after_flush(struct udevice *dev)
{
	struct simple_video_priv *priv = dev_get_priv(dev);
	struct video_priv *video = dev_get_uclass_priv(dev);

	if (!priv->courbet_command_mode || !video->fb_size)
		return 0;
	if (video->damage.xend <= video->damage.xstart ||
	    video->damage.yend <= video->damage.ystart)
		return 0;

	{
		u32 status;
		int ret = readl_poll_sleep_timeout(
			(void __iomem *)0x0ae0201c, status,
			!(status & BIT(0)), 10, 50000);
		if (ret)
			return ret;
	}
	writel(1, (void __iomem *)0x0ae0201c); /* MDP CTL0_START */
	return 0;
}

static const struct video_ops simple_video_ops = {
	.video_sync_after_flush = simple_video_sync_after_flush,
};

static int simple_video_probe(struct udevice *dev)
{
	struct video_uc_plat *plat = dev_get_uclass_plat(dev);
	struct video_priv *uc_priv = dev_get_uclass_priv(dev);
	ofnode node = dev_ofnode(dev);
	const char *format;
	int ret;
	fdt_addr_t base;
	fdt_size_t size;
	u32 width, height, rot = 0;

	base = dev_read_addr_size(dev, &size);
	if (base == FDT_ADDR_T_NONE) {
		debug("%s: Failed to decode memory region\n", __func__);
		return -EINVAL;
	}

	debug("%s: base=%llx, size=%llu\n",
	      __func__, (unsigned long long)base, (unsigned long long)size);

	/*
	 * TODO is there some way to reserve the framebuffer
	 * region so it isn't clobbered?
	 */
	plat->base = base;
	plat->size = size;

	video_set_flush_dcache(dev, true);
	((struct simple_video_priv *)dev_get_priv(dev))->courbet_command_mode =
		dev_read_bool(dev, "lunar,courbet-command-mode");

	debug("%s: Query resolution...\n", __func__);

	ret = ofnode_read_u32(node, "width", &width);
	ret = ret ?: ofnode_read_u32(node, "height", &height);
	if (ret || !width || !height) {
		log_err("%s: invalid width or height: %d\n", __func__, ret);
		return ret ?: -EINVAL;
	}
	ofnode_read_u32(node, "rot", &rot);
	uc_priv->rot = rot;
	uc_priv->xsize = width;
	uc_priv->ysize = height;

	format = ofnode_read_string(node, "format");
	debug("%s: %dx%d@%s\n", __func__, uc_priv->xsize, uc_priv->ysize, format);

	if (!format) {
		log_err("%s: please add required property \"format\"\n", __func__);
		return -EINVAL;
	}

	if (strcmp(format, "r5g6b5") == 0) {
		uc_priv->bpix = VIDEO_BPP16;
	} else if (strcmp(format, "a8b8g8r8") == 0 ||
		   strcmp(format, "x8b8g8r8") == 0) {
		uc_priv->bpix = VIDEO_BPP32;
		uc_priv->format = VIDEO_X8B8G8R8;
	} else if (strcmp(format, "a8r8g8b8") == 0 ||
		   strcmp(format, "x8r8g8b8") == 0) {
		uc_priv->bpix = VIDEO_BPP32;
		uc_priv->format = VIDEO_X8R8G8B8;
	} else if (strcmp(format, "a2r10g10b10") == 0 ||
		   strcmp(format, "x2r10g10b10") == 0) {
		uc_priv->bpix = VIDEO_BPP32;
		uc_priv->format = VIDEO_X2R10G10B10;
	} else {
		log_err("%s: invalid format: %s\n", __func__, format);
		return -EINVAL;
	}

	if (((struct simple_video_priv *)dev_get_priv(dev))->courbet_command_mode) {
		if (base != 0x9c000000 || width != 1080 || height != 2400)
			return -EINVAL;
		return courbet_panel_handoff();
	}
	return 0;
}

static const struct udevice_id simple_video_ids[] = {
	{ .compatible = "simple-framebuffer" },
	{ }
};

U_BOOT_DRIVER(simple_video) = {
	.name	= "simple_video",
	.id	= UCLASS_VIDEO,
	.of_match = simple_video_ids,
	.probe	= simple_video_probe,
	.ops	= &simple_video_ops,
	.priv_auto = sizeof(struct simple_video_priv),
};
