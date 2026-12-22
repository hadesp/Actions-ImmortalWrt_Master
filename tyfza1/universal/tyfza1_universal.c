// SPDX-License-Identifier: GPL-2.0-only
/* Early TYFZA1 DT selection. No flash, bootloader, or PHY data-register writes. */
#ifdef TYFZA1_HOST_TEST
#include "host-shim.h"
#else
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/libfdt.h>
#include <linux/string.h>
#include <asm/early_ioremap.h>
#include <asm/sysreg.h>
#endif

#define TY_PER_BASE 0x4f4329000ULL
#define TY_GLOBAL_BASE 0xf4320000ULL
#define TY_GPIO_MASK (7U << 15)
#define TY_GPIO_CFG 0x32c
#define TY_GPIO_IN 0x334
#define TY_GPIO_MUX 0x10c
#define TY_MDIO_CFG 0x118
#define TY_MDIO_ADDR 0x11c
#define TY_MDIO_WRDATA 0x120
#define TY_MDIO_RDDATA 0x124
#define TY_MDIO_CTRL 0x128
#define TY_MDIO_DONE 1U
#define TY_MDIO_START (1U << 7)
#define TY_MDIO_READ (1U << 15)
#define TY_MDIO_C45 (1U << 16)
#define TY_MDIO_C45_READ (3U << 18)
#define TY_PHY_ID 0x001cc840U
#define TY_PHY_MASK 0xfffffff0U

static unsigned char ty_dtb_work[256 * 1024] __initdata __aligned(8);

int __init tyfza1_universal_fixup(void *fdt);

struct ty_variant {
	const char *profile;
	const char *compatible;
};

static const struct ty_variant ty_variants[] __initconst = {
	{ "tianyi_tyfza1_2p5g", "tianyi,tyfza1-2p5g" },
	{ "tianyi_tyfza1_2p5g_asic", "tianyi,tyfza1-2p5g-asic" },
	{ "tianyi_tyfza1_4ge", "tianyi,tyfza1-4ge" },
	{ "tianyi_tyfza1_4ge_asic", "tianyi,tyfza1-4ge-asic" },
};

static u64 __init ty_ticks(void)
{
	return read_sysreg(cntpct_el0);
}

static void __init ty_wait_us(u32 us, u64 freq)
{
	u64 end = ty_ticks() + freq * us / 1000000;

	while ((s64)(ty_ticks() - end) < 0)
		cpu_relax();
}

static int __init ty_mdio_xfer(void __iomem *per, u32 cmd, u16 value,
			     bool read, u64 freq)
{
	u64 end;
	u32 status;

	writel(TY_MDIO_DONE, per + TY_MDIO_CTRL);
	writel(cmd, per + TY_MDIO_ADDR);
	if (!read)
		writel(value, per + TY_MDIO_WRDATA);
	writel(TY_MDIO_START, per + TY_MDIO_CTRL);
	end = ty_ticks() + freq / 20; /* Same 50 ms bound as the native MDIO driver. */
	do {
		status = readl(per + TY_MDIO_CTRL);
		if (status & TY_MDIO_DONE) {
			int result = read ? readl(per + TY_MDIO_RDDATA) & 0xffff : 0;

			writel(TY_MDIO_DONE, per + TY_MDIO_CTRL);
			return result;
		}
		cpu_relax();
	} while ((s64)(ty_ticks() - end) < 0);
	return -ETIMEDOUT;
}

static int __init ty_phy_reg(void __iomem *per, int reg, bool c45, u64 freq)
{
	u32 cmd = 7U; /* External RTL8221B is wired to address 7. */
	int result;

	if (!c45)
		return ty_mdio_xfer(per, cmd | ((u32)reg << 8) | TY_MDIO_READ,
				    0, true, freq);
	cmd |= TY_MDIO_C45 | (1U << 8); /* PMA/PMD MMD, as in realtek_hisgmii.c. */
	result = ty_mdio_xfer(per, cmd, reg, false, freq);
	if (result < 0)
		return result;
	return ty_mdio_xfer(per, cmd | TY_MDIO_C45_READ | TY_MDIO_READ,
			    0, true, freq);
}

static int __init ty_detect_phy(void __iomem *per, u64 freq)
{
	bool unexpected = false;
	int attempt, mode;

	for (attempt = 0; attempt < 20; attempt++) {
		for (mode = 0; mode < 2; mode++) {
			int hi = ty_phy_reg(per, 2, mode == 0, freq);
			int lo;
			u32 id;

			if (hi < 0)
				return hi;
			lo = ty_phy_reg(per, 3, mode == 0, freq);
			if (lo < 0)
				return lo;
			id = ((u32)hi << 16) | (u32)lo;
			if ((id & TY_PHY_MASK) == TY_PHY_ID)
				return 1;
			if (id != 0 && id != 0xffffffffU)
				unexpected = true;
		}
		ty_wait_us(50000, freq);
	}
	return unexpected ? -ENODEV : 0;
}

/*
 * Mirror cane_mdio_read_direct() in the pinned openwrt-fttr driver.
 * C22 writes ONLY set the indirect read address at PHY 15. Never touch
 * the data-write window (0x12/0x13), SPI, PROG_B or reset lines.
 */
static int __init ty_cane_id(void __iomem *per, u64 freq)
{
	const u32 addr = 0x00c00044U;
	int ret, lo, hi;

	ret = ty_mdio_xfer(per, 15U | (0x10U << 8), addr & 0xffffU, false, freq);
	if (ret < 0)
		return ret;
	ret = ty_mdio_xfer(per, 15U | (0x11U << 8), (addr >> 16) | 0x8000U,
			   false, freq);
	if (ret < 0)
		return ret;
	lo = ty_mdio_xfer(per, 15U | (0x14U << 8) | TY_MDIO_READ, 0, true, freq);
	if (lo < 0)
		return lo;
	hi = ty_mdio_xfer(per, 15U | (0x15U << 8) | TY_MDIO_READ, 0, true, freq);
	return hi < 0 ? hi : lo;
}

/* An unconfigured FPGA can return all zeroes or ones. Only a positive
 * UMM1001M signature overrides the GPIO fallback. Allow cold power-up.
 */
static bool __init ty_has_umm1001m(void __iomem *per, u64 freq)
{
	int i, matches = 0;

	for (i = 0; i < 21; i++) {
		int id = ty_cane_id(per, freq);

		if (id < 0)
			break;
		matches = id == 0x9690 ? matches + 1 : 0;
		if (matches == 2)
			return true;
		if (i < 20)
			ty_wait_us(50000, freq);
	}
	return false;
}

static int __init ty_detect_variant(void)
{
	void __iomem *per, *global;
	u32 cfg, mux, mdio_cfg, mdio_addr, mdio_data, strap, sample;
	u64 freq = read_sysreg(cntfrq_el0);
	int i, phy, result;
	bool umm, unstable = false;

	if (!freq)
		return -EIO;
	per = early_ioremap(TY_PER_BASE, 4096);
	if (!per)
		return -ENOMEM;
	global = early_ioremap(TY_GLOBAL_BASE, 4096);
	if (!global) {
		early_iounmap(per, 4096);
		return -ENOMEM;
	}
	/* Sample the vendor straps as a fallback for boards without an ID. */
	cfg = readl(per + TY_GPIO_CFG);
	mux = readl(global + TY_GPIO_MUX);
	writel(mux | TY_GPIO_MASK, global + TY_GPIO_MUX);
	writel(cfg | TY_GPIO_MASK, per + TY_GPIO_CFG);
	ty_wait_us(20, freq);
	strap = (readl(per + TY_GPIO_IN) >> 15) & 7;
	for (i = 0; i < 3; i++) {
		ty_wait_us(20, freq);
		sample = (readl(per + TY_GPIO_IN) >> 15) & 7;
		if (sample != strap)
			unstable = true;
	}
	writel(mux, global + TY_GPIO_MUX);
	writel(cfg, per + TY_GPIO_CFG);

	mdio_cfg = readl(per + TY_MDIO_CFG);
	mdio_addr = readl(per + TY_MDIO_ADDR);
	mdio_data = readl(per + TY_MDIO_WRDATA);
	/* Manual MDC at 2.5 MHz, preserving the other control bits. */
	writel((mdio_cfg & 0x0000ffffU) | (24U << 16) | 1U,
	       per + TY_MDIO_CFG);
	ty_wait_us(1000, freq);
	phy = ty_detect_phy(per, freq);
	umm = phy >= 0 && ty_has_umm1001m(per, freq);
	writel(mdio_addr, per + TY_MDIO_ADDR);
	writel(mdio_data, per + TY_MDIO_WRDATA);
	writel(mdio_cfg, per + TY_MDIO_CFG);
	if (phy < 0)
		result = phy;
	else if (unstable && !umm)
		result = -EIO;
	else
		result = (phy ? 0 : 2) + (umm || strap == 6);
	pr_info("TYFZA1 universal: GPIO=%u unstable=%d UMM1001M=%d RTL8221B=%d\n",
		strap, unstable, umm, phy);
	early_iounmap(global, 4096);
	early_iounmap(per, 4096);
	return result;
}

static int __init ty_preserve_boot_state(const void *outer, void *selected)
{
	int src = fdt_path_offset(outer, "/chosen");
	int dst = fdt_path_offset(selected, "/chosen");
	int offset, i, result;

	if (src < 0 || dst < 0)
		return -EINVAL;
	fdt_for_each_property_offset(offset, outer, src) {
		const char *name;
		const void *value;
		int len;

		value = fdt_getprop_by_offset(outer, offset, &name, &len);
		if (!value || len < 0)
			return -EINVAL;
		/* These are local phandles and must stay from the selected tree. */
		if (!strcmp(name, "rootdisk") || !strcmp(name, "phandle") ||
		    !strcmp(name, "linux,phandle"))
			continue;
		result = fdt_setprop(selected, dst, name, value, len);
		if (result)
			return result;
	}
	/* Keep memory sizing and reservations supplied by U-Boot. */
	src = fdt_node_offset_by_prop_value(outer, -1, "device_type", "memory", 7);
	dst = fdt_node_offset_by_prop_value(selected, -1, "device_type", "memory", 7);
	if (src >= 0 && dst >= 0) {
		int len;
		const void *reg = fdt_getprop(outer, src, "reg", &len);

		if (!reg || len <= 0)
			return -EINVAL;
		result = fdt_setprop(selected, dst, "reg", reg, len);
		if (result)
			return result;
	} else {
		return -EINVAL;
	}
	for (i = 0; i < fdt_num_mem_rsv(outer); i++) {
		u64 address, size;

		result = fdt_get_mem_rsv(outer, i, &address, &size);
		if (result)
			return result;
		result = fdt_add_mem_rsv(selected, address, size);
		if (result)
			return result;
	}
	return 0;
}

int __init tyfza1_universal_fixup(void *fdt)
{
	const struct ty_variant *variant;
	const void *blob;
	int container, node, length, result, capacity;

	if (fdt_node_check_compatible(fdt, 0, "tianyi,tyfza1-universal"))
		return 0;
	capacity = fdt_totalsize(fdt);
	container = fdt_path_offset(fdt, "/tyfza1-variants");
	if (container < 0)
		return -EINVAL;
	result = ty_detect_variant();
	if (result < 0 || (unsigned int)result >= ARRAY_SIZE(ty_variants)) {
		pr_crit("TYFZA1 universal: hardware detection failed (%d)\n", result);
		return result < 0 ? result : -EINVAL;
	}
	variant = &ty_variants[result];
	node = fdt_subnode_offset(fdt, container, variant->profile);
	if (node < 0)
		return -EINVAL;
	blob = fdt_getprop(fdt, node, "data", &length);
	if (!blob || length < (int)sizeof(struct fdt_header) ||
	    (unsigned int)length > sizeof(ty_dtb_work))
		return -EINVAL;
	/* A property is only 4-byte aligned; libfdt needs an 8-byte-aligned DTB. */
	memcpy(ty_dtb_work, blob, length);
	if (fdt_check_header(ty_dtb_work) || fdt_totalsize(ty_dtb_work) != (u32)length ||
	    fdt_node_check_compatible(ty_dtb_work, 0, variant->compatible))
		return -EINVAL;
	result = fdt_open_into(ty_dtb_work, ty_dtb_work, sizeof(ty_dtb_work));
	if (result)
		return result;
	result = ty_preserve_boot_state(fdt, ty_dtb_work);
	if (result)
		return result;
	result = fdt_pack(ty_dtb_work);
	if (result || fdt_totalsize(ty_dtb_work) > (unsigned int)capacity)
		return result ? result : -ENOSPC;
	memcpy(fdt, ty_dtb_work, fdt_totalsize(ty_dtb_work));
	pr_info("TYFZA1 universal: selected %s before device initialization\n",
		variant->profile);
	return 1;
}
