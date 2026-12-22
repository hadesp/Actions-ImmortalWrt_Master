// SPDX-License-Identifier: GPL-2.0-only
#define TYFZA1_HOST_TEST
#include "tyfza1_universal.c"
#include <assert.h>

static u32 test_per[1024], test_global[1024];
static u64 test_clock;
static u32 test_phy, test_strap;
static int cane_stage, cane_reads, cane_ready, cane_timeout, cane_glitch;
static u16 cane_reply;
static int test_maps, test_reads, test_reg, test_timeout, test_unstable;

static u64 test_read_cntpct_el0(void) { return test_clock += 1000; }
static u64 test_read_cntfrq_el0(void) { return 1000000; }
static void *early_ioremap(u64 physical, size_t size)
{
	assert(size == 4096);
	test_maps++;
	if (physical == TY_PER_BASE) return test_per;
	assert(physical == TY_GLOBAL_BASE);
	return test_global;
}
static void early_iounmap(void *address, size_t size)
{
	assert((address == test_per || address == test_global) && size == 4096);
	test_maps--;
}
static u32 readl(const void *address)
{
	if (address == (char *)test_per + TY_GPIO_IN) {
		test_reads++;
		return ((test_unstable && test_reads > 1) ? test_strap ^ 1 : test_strap) << 15;
	}
	return *(const u32 *)address;
}
static void writel(u32 value, void *address)
{
	*(u32 *)address = value;
	if (address == (char *)test_per + TY_MDIO_CTRL) {
		if (value == TY_MDIO_DONE) {
			test_per[TY_MDIO_CTRL / 4] = 0;
		} else if (value == TY_MDIO_START && !test_timeout) {
			u32 cmd = test_per[TY_MDIO_ADDR / 4];
			if ((cmd & 31) == 15) {
				u32 reg = (cmd >> 8) & 31;
				u32 data = test_per[TY_MDIO_WRDATA / 4];

				assert(!(cmd & TY_MDIO_C45));
				if (cane_timeout)
					return;
				switch (cane_stage) {
				case 0:
					assert(reg == 0x10 && !(cmd & TY_MDIO_READ) && data == 0x44);
					break;
				case 1:
					assert(reg == 0x11 && !(cmd & TY_MDIO_READ) && data == 0x80c0);
					break;
				case 2:
					assert(reg == 0x14 && (cmd & TY_MDIO_READ));
					test_per[TY_MDIO_RDDATA / 4] =
						(cane_reads < cane_ready || (cane_glitch && cane_reads)) ?
						0xffff : cane_reply;
					break;
				case 3:
					assert(reg == 0x15 && (cmd & TY_MDIO_READ));
					test_per[TY_MDIO_RDDATA / 4] = 0x1234;
					cane_reads++;
					break;
				}
				cane_stage = (cane_stage + 1) % 4;
				test_per[TY_MDIO_CTRL / 4] = TY_MDIO_DONE;
				return;
			}
			assert((cmd & 31) == 7);
			if ((cmd & TY_MDIO_C45) && !(cmd & TY_MDIO_C45_READ))
				test_reg = test_per[TY_MDIO_WRDATA / 4];
			else if (!(cmd & TY_MDIO_C45))
				test_reg = (cmd >> 8) & 31;
			test_per[TY_MDIO_RDDATA / 4] = test_reg == 2 ? test_phy >> 16 : test_phy & 0xffff;
			test_per[TY_MDIO_CTRL / 4] = TY_MDIO_DONE;
		}
	}
}

static void initialize(unsigned int strap, u32 phy)
{
	memset(test_per, 0, sizeof(test_per));
	memset(test_global, 0, sizeof(test_global));
	test_strap = strap;
	test_phy = phy;
	cane_stage = cane_reads = cane_ready = cane_timeout = cane_glitch = 0;
	cane_reply = 0xffff;
	test_clock = 0;
	test_maps = test_reads = test_timeout = test_unstable = 0;
	test_per[TY_GPIO_CFG / 4] = 0x12345678;
	test_global[TY_GPIO_MUX / 4] = 0x87654321;
	test_per[TY_MDIO_CFG / 4] = 0x10000001;
	test_per[TY_MDIO_ADDR / 4] = 0x42424242;
	test_per[TY_MDIO_WRDATA / 4] = 0x51515151;
}

static void verify_registers(void)
{
	assert(!test_maps && !cane_stage);
	assert(test_per[TY_GPIO_CFG / 4] == 0x12345678);
	assert(test_global[TY_GPIO_MUX / 4] == 0x87654321);
	assert(test_per[TY_MDIO_CFG / 4] == 0x10000001);
	assert(test_per[TY_MDIO_ADDR / 4] == 0x42424242);
	assert(test_per[TY_MDIO_WRDATA / 4] == 0x51515151);
}

int main(int argc, char **argv)
{
	unsigned char original[256 * 1024] __aligned(8), working[256 * 1024] __aligned(8);
	FILE *file;
	size_t length;
	unsigned int strap, rev, scenario, cases = 0;
	int result, node, len;
	u32 rootdisk;
	fdt64_t initrd;
	unsigned char seed[16], kaslr[8] = {0x42};
	const char *arg;
	assert(argc == 2);
	file = fopen(argv[1], "rb");
	assert(file);
	length = fread(original, 1, sizeof(original), file);
	assert(!ferror(file) && feof(file));
	fclose(file);
	assert(!fdt_check_header(original));
	assert(length == fdt_totalsize(original));
	assert(!fdt_open_into(original, original, sizeof(original)));
	node = fdt_path_offset(original, "/chosen");
	assert(node >= 0);
	assert(!fdt_setprop_string(original, node, "bootargs", "console=ttyS0 test-loader-arguments"));
	memset(seed, 0xa5, sizeof(seed));
	assert(!fdt_setprop(original, node, "rng-seed", seed, sizeof(seed)));
	assert(!fdt_setprop(original, node, "kaslr-seed", kaslr, sizeof(kaslr)));
	initrd = cpu_to_fdt64(0x18000000);
	assert(!fdt_setprop(original, node, "linux,initrd-start", &initrd, sizeof(initrd)));
	assert(!fdt_setprop_u32(original, node, "rootdisk", 0x999));
	assert(!fdt_add_mem_rsv(original, 0x18000000, 0x100000));
	assert(!fdt_pack(original));
	length = fdt_totalsize(original);
	/* For every PHY revision and strap, cover absent buses, real ASICs,
	 * delayed readiness, stale single reads and a timeout at PHY 15. */
	for (scenario = 0; scenario < 8; scenario++)
	for (strap = 0; strap < 8; strap++) {
		for (rev = 0; rev < 18; rev++) {
			u32 phy = rev < 16 ? TY_PHY_ID | rev : (rev == 16 ? 0 : 0xffffffffU);
			int expected = (rev < 16 ? 0 : 2) + (strap == 6 ? 1 : 0);
			u64 reserved_addr, reserved_size;

			memcpy(working, original, length);
			initialize(strap, phy);
			switch (scenario) {
			case 0: break;
			case 1: cane_reply = 0; break;
			case 2: cane_reply = 0x9670; break;
			case 3: cane_timeout = 1; break;
			case 4: cane_reply = 0x9690; cane_glitch = 1; break;
			default:
				cane_reply = 0x9690;
				cane_ready = scenario == 6 ? 19 : 0;
				test_unstable = scenario == 7;
				expected = rev < 16 ? 1 : 3;
				break;
			}
			result = tyfza1_universal_fixup(working);
			if (scenario >= 5)
				assert(cane_reads == cane_ready + 2);
			assert(result == 1);
			assert(!fdt_node_check_compatible(working, 0, ty_variants[expected].compatible));
			node = fdt_path_offset(working, "/chosen");
			arg = fdt_getprop(working, node, "bootargs", &len);
			assert(arg && !strcmp(arg, "console=ttyS0 test-loader-arguments"));
			arg = fdt_getprop(working, node, "rng-seed", &len);
			assert(arg && len == 16 && (unsigned char)arg[0] == 0xa5);
			arg = fdt_getprop(working, node, "kaslr-seed", &len);
			assert(arg && len == 8 && (unsigned char)arg[0] == 0x42);
			arg = fdt_getprop(working, node, "linux,initrd-start", &len);
			assert(arg && len == 8);
			memcpy(&initrd, arg, sizeof(initrd));
			assert(fdt64_to_cpu(initrd) == 0x18000000);
			rootdisk = fdt32_to_cpu(*(const fdt32_t *)fdt_getprop(working, node, "rootdisk", &len));
			assert(rootdisk == 0x100U + (unsigned int)expected);
			assert(fdt_num_mem_rsv(working) > 0);
			assert(!fdt_get_mem_rsv(working, fdt_num_mem_rsv(working) - 1, &reserved_addr, &reserved_size));
			assert(reserved_addr == 0x18000000 && reserved_size == 0x100000);
			verify_registers();
			cases++;
		}
	}
	memcpy(working, original, length);
	initialize(6, 0x12345678);
	assert(tyfza1_universal_fixup(working) < 0);
	assert(!memcmp(working, original, length));
	verify_registers();
	memcpy(working, original, length);
	initialize(6, TY_PHY_ID);
	test_timeout = 1;
	assert(tyfza1_universal_fixup(working) == -ETIMEDOUT);
	assert(!memcmp(working, original, length));
	verify_registers();
	memcpy(working, original, length);
	initialize(6, TY_PHY_ID);
	test_unstable = 1;
	assert(tyfza1_universal_fixup(working) == -EIO);
	assert(!memcmp(working, original, length));
	verify_registers();
	printf("PASS: %u GPIO/PHY/UMM1001M cases; loader bootargs, initrd, entropy seeds, rootdisk and memory reservations; safe error paths\n", cases);
	return 0;
}
