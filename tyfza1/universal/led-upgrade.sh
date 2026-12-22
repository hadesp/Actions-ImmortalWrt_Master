#!/bin/sh
# Only migrate the complete old stock FPGA netdev layout on an ASIC.
# Preserve custom LED configurations and all other system settings.
case "$(cat /tmp/sysinfo/board_name)" in
	tianyi,tyfza1-2p5g-asic|tianyi,tyfza1-4ge-asic) ;;
	*) exit 0 ;;
esac
for i in 1 2 3 4; do
	section="system.led_lan$i"
	[ "$(uci -q get "$section")" = led ] || exit 0
	[ "$(uci -q get "$section.trigger")" = netdev ] || exit 0
	[ "$(uci -q get "$section.dev")" = "lan$i" ] || exit 0
	[ "$(uci -q get "$section.sysfs")" = "LED_EPHY$((i - 1))" ] || exit 0
done
for i in 1 2 3 4; do
	uci -q set "system.led_lan$i.sysfs=LED_EPHY$((4 - i))" || exit 1
done
uci -q commit system
