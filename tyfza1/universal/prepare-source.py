#!/usr/bin/env python3
"""Add a distinct universal target while keeping every original target intact."""
import json
import shutil
from pathlib import Path

here = Path(__file__).resolve().parent
root = Path.cwd()
models = json.loads((here / 'models.json').read_text())
image = root / 'target/linux/rtl9617c/image/Makefile'
text = image.read_text()
if 'define Device/tianyi_tyfza1_universal\n' in text:
    raise SystemExit('Universal target already exists; refusing an unexpected duplicate')
for model in models.values():
    source = root / 'target/linux/rtl9617c/dts' / (model['dts'] + '.dts')
    if not source.is_file():
        raise SystemExit(f'Missing original board DTS: {source}')
definition = '''
# Experimental: a bootstrap DTB carries four original board trees. The early
# ARM64 selector installs the matching tree before early_init_dt_scan().
define Build/tyfza1-universal-dtb
\tpython3 $(TOPDIR)/scripts/mkits-tyfza1-universal.py --kdir $(KDIR) --output $(KDIR)/image-tyfza1-universal.dtb --models $(TOPDIR)/scripts/tyfza1-universal-models.json
endef

define Device/tianyi_tyfza1_universal
  DEVICE_VENDOR := Tianyi
  DEVICE_MODEL := TYFZA1
  DEVICE_VARIANT := Universal 2.5G/4GE FPGA/ASIC (Experimental)
  SUPPORTED_DEVICES := @BOARDS@
  DEVICE_DTS := @DTBS@
  DEVICE_PACKAGES := $(RTL9617C_COMMON_PACKAGES) $(RTL9617C_WIFI_PACKAGES) $(RTL9617C_FXS_PACKAGES) $(RTL9617C_TYFZA1_FPGA_PACKAGES)
  KERNEL_INITRAMFS = kernel-bin | gzip | tyfza1-universal-dtb | fit gzip $$(KDIR)/image-tyfza1-universal.dtb with-initrd | pad-to 128k
  IMAGE/sysupgrade.itb = append-kernel | tyfza1-universal-dtb | fit gzip $$(KDIR)/image-tyfza1-universal.dtb external-static-with-rootfs | pad-rootfs | append-metadata
endef
TARGET_DEVICES += tianyi_tyfza1_universal

'''
definition = definition.replace('@BOARDS@', ' '.join(m['board'] for m in models.values()))
definition = definition.replace('@DTBS@', ' '.join(m['dts'] for m in models.values()))
marker = '$(eval $(call BuildImage))'
if text.count(marker) != 1:
    raise SystemExit('Unexpected image Makefile layout')
image.write_text(text.replace(marker, definition + marker))
kernel_source = root / 'target/linux/rtl9617c/files-6.18/arch/arm64/kernel/tyfza1_universal.c'
kernel_source.parent.mkdir(parents=True, exist_ok=True)
shutil.copyfile(here / 'tyfza1_universal.c', kernel_source)
shutil.copyfile(here / 'kernel.patch', root / 'target/linux/rtl9617c/patches-6.18/990-tyfza1-universal-early-dtb.patch')
shutil.copyfile(here / 'make-bootstrap.py', root / 'scripts/mkits-tyfza1-universal.py')
shutil.copyfile(here / 'models.json', root / 'scripts/tyfza1-universal-models.json')
# tools-only already builds dumpimage, but upstream installs only mkimage and
# mkenvimage. Install its matching host extractor for the final FIT checks.
mkimage = root / 'tools/mkimage/Makefile'
tools = mkimage.read_text()
anchor = '\t$(CP) $(HOST_BUILD_DIR)/tools/mkimage $(STAGING_DIR_HOST)/bin/'
if tools.count(anchor) != 1:
    raise SystemExit('Unexpected mkimage host installation rules')
mkimage.write_text(tools.replace(anchor, anchor + '\n\t$(CP) $(HOST_BUILD_DIR)/tools/dumpimage $(STAGING_DIR_HOST)/bin/'))
print('Added separate universal profile, four board DTBs, and early selector kernel patch')
