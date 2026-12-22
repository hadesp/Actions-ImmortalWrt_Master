# TYFZA1 four-model universal image — experimental

This is a separate target, not a rename of one board's firmware. One FIT
sysupgrade image embeds four complete original board DTBs and the common
OpenClash/PE/WFO/QoS v2/IPTV v2/Chinese LuCI system.

An early ARM64 hook runs before `early_init_dt_scan()` and device creation.
It identifies ASIC/FPGA from GPIO113:111, following the published vendor/U-Boot
strap mapping (raw `110` is ASIC, other patterns are FPGA). It probes address 7
for the RTL8221B PHY through the native MDIO protocol to distinguish 2.5G from
4GE. It then installs the corresponding unmodified DTB, preserving loader
bootargs, initrd locations, entropy seeds, memory sizing and reservations.
Unstable straps, a failed MDIO transaction, or an unexpected PHY ID stop the
selection instead of applying a guessed hardware tree. The selector restores
the temporary GPIO and MDIO register settings and does not write flash or
change U-Boot.

The two independent 2.5G builds are unchanged. This image is a prerelease until
GPIO detection, cold-boot PHY detection, every Ethernet port, wireless, PON,
FTTR, LEDs and upgrades have been checked on all four physical variants.
Compilation, host simulation, DTB identity and package manifest checks are
not physical device validation. Keep the existing U-Boot recovery available.

Sources of the hardware mapping:

- https://github.com/lyq1996/rtl9617c-uboot/blob/main/board/tianyi/tyfza1/hwrev.c
- https://github.com/lyq1996/rtl9617c-uboot/blob/main/arch/arm/mach-realtek/rtl9617c/gpio.c
- crysister source 683c49de1d5b: mdio-realtek-taurus.c, realtek_hisgmii.c,
  and the four original rtl9617c-tianyi-tyfza1 board DTS files.
