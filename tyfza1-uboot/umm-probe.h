/* SPDX-License-Identifier: GPL-2.0-only */
/* Included once in hwrev.c. Use the NI driver's bounded MDIO transfer. */
static int tyfza1_read_umm_id(void)
{
	int ret, lo, hi;

	/* Indirect read of Cane 0x00c00044, MDIO 15. Address window only. */
	ret = rtl9617c_mdio_transfer(15U | (0x10U << 8), 0x0044, false);
	if (ret < 0)
		return ret;
	ret = rtl9617c_mdio_transfer(15U | (0x11U << 8), 0x80c0, false);
	if (ret < 0)
		return ret;
	lo = rtl9617c_mdio_transfer(15U | (0x14U << 8) | BIT(15), 0, true);
	if (lo < 0)
		return lo;
	hi = rtl9617c_mdio_transfer(15U | (0x15U << 8) | BIT(15), 0, true);
	return hi < 0 ? hi : lo;
}

/* Reset was already sampled on GPIO8, common to both boards. Update the
 * cached variant after GPHY init, before LEDs or the web service start.
 */
void tyfza1_confirm_hwrev(void)
{
	u32 cfg, addr, data;
	int i, id, hits = 0;

	tyfza1_hwrev();
	cfg = readl(PER_MDIO_CFG);
	addr = readl(PER_MDIO_ADDR);
	data = readl(PER_MDIO_WRDATA);
	writel((cfg & 0xffffU) | (24U << 16) | 1U, PER_MDIO_CFG);
	udelay(1000);
	for (i = 0; i < 21; ++i) {
		id = tyfza1_read_umm_id();
		if (id < 0)
			break;
		hits = id == 0x9690 ? hits + 1 : 0;
		if (hits == 2) {
			hwrev = TYFZA1_HWREV_ASIC;
			break;
		}
		if (i < 20)
			udelay(50000);
	}
	writel(addr, PER_MDIO_ADDR);
	writel(data, PER_MDIO_WRDATA);
	writel(cfg, PER_MDIO_CFG);
	printf("TYFZA1 test v2: UMM1001M=%d, source=%s\n",
	       hits == 2, hits == 2 ? "MDIO" : "GPIO");
}
