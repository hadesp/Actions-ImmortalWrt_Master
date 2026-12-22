#!/usr/bin/env python3
from prepare import here, edit, copyfile, Path

fs = Path("board/realtek/failsafe")
cfg = Path("configs/tianyi-tyfza1_defconfig")
edit(cfg, 'CONFIG_IDENT_STRING=" TYFZA1-UMM-test-v2"', '''CONFIG_IDENT_STRING=" TYFZA1-BL33-v3-test"
CONFIG_FIT_SIGNATURE=y
CONFIG_RSA=y
CONFIG_RSA_VERIFY_WITH_PKEY=y
CONFIG_SHA256=y''')
key = bytes.fromhex((here/'update-public.hex').read_text())
assert len(key) == 270
(fs/'ty-public.h').write_text('static unsigned char ty_pub[] = {' + ','.join(map(str,key)) + '};\n')
copyfile(here/'bl33-update.h', fs/'bl33-update.h')
edit(fs/'recovery.c','int rtk_validate_loader(const void *image, size_t size)',
     '#include "bl33-update.h"\n\nint rtk_validate_loader(const void *image, size_t size)')
edit(fs/'recovery.h','int rtk_rebuild_ubi(', '''int rtk_install_bl33(const void *image, size_t size, const struct storage_job *job);
int rtk_rebuild_ubi(''')
sc=fs/'session.c'
edit(sc, '\tW_UBOOT,','\tW_UBOOT,\n\tW_BL33,')
edit(sc, '\t[W_UBOOT]', '\t[W_BL33] = { "bl33", true },\n\t[W_UBOOT]')
edit(sc,'\tcase W_UBOOT:\n\t\tif (size', '''	case W_BL33:
		if (size < 1304 || size > 524288) {
			httpd_reply_error(reply, 400, "invalid BL33 package size");
			return -EINVAL;
		}
		target = l->boot_mtd;
		break;
	case W_UBOOT:
		if (size''')
edit(sc,'\tcase W_UBOOT:\n\t\tret = rtk_install_boot', '''	case W_BL33:
		ret = rtk_install_bl33(w.buf, w.size, &ctx);
		if (ret)
			return fail(ret, "BL33 rejected or write failed (%d). Check the log. Do not power off.", ret);
		break;
	case W_UBOOT:
		ret = rtk_install_boot''')
page=fs/'page.html'
edit(page,'<h3 class="settings-heading">mtd0 镜像</h3>', '''<h3 class="settings-heading">仅更新 BL33 · TYFZA1</h3>
<p class="settings-help">四款共用一个 .bl33 文件。先备份 boot 分区。设备在内存中验签并核对原机 BL2、BL31，保留两者内容以及 GPT。仅写入有变化的 FIP 擦除块，共用块会擦写。请勿断电。</p>
<label class="file"><input id="bl33File" type="file" accept=".bl33"><b>选择已签名的 BL33 包</b><span>未选择文件</span></label>
</div><div class="settings-section">
<h3 class="settings-heading">完整 mtd0 镜像</h3>''')
edit(page,"mountFlow(el('ubootFile'),", """mountFlow(el('bl33File'),'仅更新 BL33',{
 validate:file=>{if(!file.name.toLowerCase().endsWith('.bl33')||file.size<1304||file.size>524288)throw new Error('请选择已签名的 TYFZA1 .bl33 文件')},
 go:file=>upload('bl33','',file)});
mountFlow(el('ubootFile'),""")
# One universal BL33. Version-specific stock copies remain outside this file.
edit(Path('tools/release/build_bl33.sh'), '#define STUB_BOARD "\x24{board_id}"', '#define STUB_BOARD "TYFZA1 BL33 UNIVERSAL"')
