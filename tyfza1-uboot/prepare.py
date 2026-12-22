#!/usr/bin/env python3
"""Patch the pinned, unmodified TYFZA1 sources in a disposable build tree."""
from pathlib import Path
from shutil import copyfile

here = Path(__file__).resolve().parent
board = Path("board/tianyi/tyfza1")

def edit(path, old, new):
    data = path.read_text()
    if data.count(old) != 1:
        raise SystemExit(f"Unexpected source in {path}: {old!r}")
    path.write_text(data.replace(old, new))

sig = "int rtl9617c_mdio_transfer(u32 address, u16 value, bool read)"
edit(Path("drivers/net/rtl9617c_ni.c"), "static " + sig, sig)
edit(Path("include/rtl9617c_ni.h"), "#include <linux/types.h>", "#include <linux/types.h>\n\n" + sig + ";")
edit(board/"hwrev.h", "unsigned int tyfza1_hwrev_strap(void);",
     "unsigned int tyfza1_hwrev_strap(void);\nvoid tyfza1_confirm_hwrev(void);")
edit(board/"hwrev.c", "#include <config.h>", """#include <config.h>
#include <asm/io.h>
#include <asm/arch/registers.h>
#include <linux/delay.h>
#include <rtl9617c_ni.h>
#include <stdio.h>""")
copyfile(here/"umm-probe.h", board/"umm-probe.h")
with (board/"hwrev.c").open("a") as f:
    f.write('\n#include "umm-probe.h"\n')
edit(board/"board.c", "\tdesc = rtk_board_desc();",
     "\ttyfza1_confirm_hwrev();\n\tdesc = rtk_board_desc();")
# Panel sweep in physical LAN1..LAN4 order on ASIC. FPGA wiring stays intact.
pins = lambda numbers: "".join("\t{ .pin = %d, .active_low = true },\n" % n for n in numbers)
edit(board/"desc.c", pins([4,3,1,0]), pins([0,1,3,4]))
edit(board/"desc.c", "Every non-ASIC strap keeps the FPGA layout.", "Use the fallback layout when no ASIC was identified.")
edit(Path("configs/tianyi-tyfza1_defconfig"), 'CONFIG_IDENT_STRING=" TYFZA1"', 'CONFIG_IDENT_STRING=" TYFZA1-UMM-test-v2"')
desc = (board/"desc.c").read_text()
assert desc.count(".reset_pin = 8,") == 2
assert desc.count(".reset_active_low = true,") == 2
assert ".pwr = { .pin = 11 }" in desc and ".pwr = { .pin = 70, .active_low = true }" in desc
