# TYFZA1 four-model universal image — experimental

This is a separate target, not a rename of one board's firmware. One FIT
sysupgrade image embeds four complete original board DTBs and the common
OpenClash/PE/WFO/QoS v2/IPTV v2/Chinese LuCI system.

An early ARM64 hook runs before `early_init_dt_scan()` and device creation.
It reads the UMM1001M chip ID via Clause 22 at MDIO address 15, following
the FTTR driver. Two consecutive low words of 0x9690 at 0x00c00044 select
ASIC even on units with non-110 straps. Reads use the indirect address
window, leaving payload writes, reset pins and the FPGA loader untouched.
If the chip is silent or has another ID, stable GPIO113:111 values provide
the original fallback (110 for ASIC). The scan allows up to one second
for chip readiness. Early MDIO availability still needs hardware testing.
A separate probe uses address 7
for the RTL8221B PHY through the native MDIO protocol to distinguish 2.5G from
4GE. It then installs the corresponding unmodified DTB, preserving loader
bootargs, initrd locations, entropy seeds, memory sizing and reservations.
Unstable straps without an ASIC match, PHY bus errors or an unexpected PHY ID stop the
selection instead of applying a guessed hardware tree. The selector restores
the temporary GPIO and MDIO register settings and does not write flash or
change U-Boot.

The two independent 2.5G builds are unchanged. This image is a prerelease until
GPIO detection, cold-boot PHY detection, every Ethernet port, wireless, PON,
FTTR, LEDs and upgrades have been checked on all four physical variants.
Compilation, host simulation, DTB identity and package manifest checks are
not physical device validation. Keep the existing U-Boot recovery available.

The final FIT verifier checks GPIO pins, polarity and labels for power,
phone, PON, LOS and four LAN ports per model. Upgrades retaining the
original four FPGA LAN mappings switch to the ASIC order on ASIC boards.
No U-Boot or firmware for the independent targets is modified.

Sources of the hardware mapping

- https://github.com/LazuliKao/openwrt-fttr/blob/c6d6dc46157fc52aa93b22fce327549e362f328b/tyfza1-cane-fpga/src/cane-fpga.c

- https://github.com/lyq1996/rtl9617c-uboot/blob/main/board/tianyi/tyfza1/hwrev.c
- https://github.com/lyq1996/rtl9617c-uboot/blob/main/arch/arm/mach-realtek/rtl9617c/gpio.c
- crysister source 683c49de1d5b: mdio-realtek-taurus.c, realtek_hisgmii.c,
  and the four original rtl9617c-tianyi-tyfza1 board DTS files.
