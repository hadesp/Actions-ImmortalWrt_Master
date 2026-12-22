# TYFZA1 unified build

One workflow and one shared package configuration cover all four variants in
`models.json`: 2.5G ASIC, 2.5G FPGA, 4GE ASIC and 4GE FPGA. The default run builds
the requested `tianyi_tyfza1_2p5g_asic` (ASIC / hardware 1.0.5) and
`tianyi_tyfza1_2p5g` (FPGA / hardware 1.0.4) as separate images. Manual runs can
select either model, both 2.5G models, or all four.
Source and feed revisions are locked in `build-lock.env` to the versions checked
on 2026-12-22. Both images use the same package requirements and their own DTS.

Includes OpenClash and its ARM64 Meta core, PE/WFO and fw4 hardware offload,
hardware QoS v2/DPI, IPTV v2 with multicast and HTTP backends, PON, FTTR,
FXS/H.248, and Simplified Chinese LuCI. OpenClash starts disabled until the user
adds a subscription. Software and hardware flow offload default to enabled.
No passwords, subscriptions, or existing router settings are embedded.

The `preflight` job resolves the selected configurations with `make defconfig`, checks
every required package and declared conflicts, then shares the exact prepared
source with the model build jobs. Compilation cannot start unless all selected models pass.
FTTR's plain dnsmasq dependency is replaced with dnsmasq-full; DHCPv6/RA remain
with odhcpd-ipv6only. QoS v1, tc-tiny, and alternative FXS daemons are excluded.
Each completed image must pass package manifest and board-ID checks before
artifact upload or release. This verifies build consistency; device behavior
still requires testing on the corresponding hardware.
