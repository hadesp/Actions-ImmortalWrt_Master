/* SPDX-License-Identifier: GPL-2.0-only */
/* Included by recovery.c and the host mock. No network-supplied offsets
 * are ever used for flash access. The file carries one BL33, two signed
 * metadata records, and no copies of BL2, BL31, GPT or reserved data. */
#define TY_TOC 416U
#define TY_RECORD (100U + TY_TOC)
#define TY_SIG 256U
#define TY_LIMIT 524288U
#define TY_BLOCK 0x20000U

#ifndef TY_HOST
#include <u-boot/rsa.h>
#include <u-boot/sha256.h>
#include "ty-public.h"
static void ty_hash(const unsigned char *p, size_t len, unsigned char *digest)
{
	sha256_csum_wd(p, len, digest, 0x10000);
}

static int ty_auth(const unsigned char *p, size_t len)
{
	struct image_sign_info info = { 0 };
	unsigned char hash[32], sig[TY_SIG];

	info.name = "sha256,rsa2048";
	info.padding = image_get_padding_algo("pkcs-1.5");
	info.checksum = image_get_checksum_algo(info.name);
	info.crypto = image_get_crypto_algo(info.name);
	info.key = ty_pub;
	info.keylen = sizeof(ty_pub);
	if (!info.padding || !info.checksum || !info.crypto ||
	    info.crypto->key_len != TY_SIG)
		return -EINVAL;
	ty_hash(p, len, hash);
	memcpy(sig, p + len, sizeof(sig));
	return rsa_verify_with_pkey(&info, hash, sig, sizeof(sig));
}
#endif

static u32 ty_get32(const unsigned char *p)
{
	return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static int ty_reconstruct(const unsigned char *p, size_t len,
			  const unsigned char *old, unsigned char *next)
{
	struct rtk_fip src, dst;
	unsigned char h2[32], h31[32], digest[32];
	const unsigned char *rec = NULL;
	unsigned char *slot = next + RTK_FIP0_OFFSET;
	size_t pos, payload, tail = 0, end, n;
	int i;

	if (len > TY_LIMIT || len < TY_SIG + 16 + 2 * TY_RECORD ||
	    memcmp(p, "TYFBL331", 8) || ty_get32(p + 12) != 2 ||
	    ty_auth(p, len - TY_SIG)) {
		puts("BL33: unrecognized or unsigned package.\n");
		return -EINVAL;
	}
	end = len - TY_SIG;
	payload = ty_get32(p + 8);
	if (!payload || payload > 466854 || payload > end - 16 ||
	    rtk_loader_parse(old, RTK_BOOT_SIZE, &src) ||
	    rtk_loader_preserves_device(old, RTK_BOOT_SIZE, old, RTK_BOOT_SIZE))
		return -EINVAL;
	ty_hash(src.bl2.data, src.bl2.size, h2);
	ty_hash(src.bl31.data, src.bl31.size, h31);
	pos = 16 + payload;
	for (i = 0; i < 2; i++) {
		if (end - pos < TY_RECORD)
			return -EINVAL;
		n = ty_get32(p + pos + 96);
		if (!n || n > 32768 || n > end - pos - TY_RECORD)
			return -EINVAL;
		if (!memcmp(p + pos, h2, 32) && !memcmp(p + pos + 32, h31, 32)) {
			if (rec)
				return -EINVAL;
			rec = p + pos;
			tail = n;
		}
		pos += TY_RECORD + n;
	}
	if (pos != end || !rec ||
	    TY_TOC + src.bl2.size + src.bl31.size + payload + tail > RTK_FIP_SIZE) {
		puts("BL33: unsupported local BL2/BL31 pair or invalid metadata.\n");
		return -EINVAL;
	}
	memcpy(next, old, RTK_BOOT_SIZE);
	memset(slot, 0xff, RTK_FIP_SIZE);
	memcpy(slot, rec + 100, TY_TOC);
	pos = TY_TOC;
	memcpy(slot + pos, src.bl2.data, src.bl2.size);
	pos += src.bl2.size;
	memcpy(slot + pos, src.bl31.data, src.bl31.size);
	pos += src.bl31.size;
	memcpy(slot + pos, p + 16, payload);
	memcpy(slot + pos + payload, rec + TY_RECORD, tail);
	ty_hash(slot, RTK_FIP_SIZE, digest);
	if (memcmp(rec + 64, digest, 32))
		return -EINVAL;
	memcpy(next + RTK_FIP1_OFFSET, slot, RTK_FIP_SIZE);
	if (rtk_loader_parse(next, RTK_BOOT_SIZE, &dst) ||
	    dst.bl33.size != payload || memcmp(dst.bl33.data, p + 16, payload) ||
	    dst.bl2.size != src.bl2.size || dst.bl31.size != src.bl31.size ||
	    memcmp(dst.bl2.data, src.bl2.data, src.bl2.size) ||
	    memcmp(dst.bl31.data, src.bl31.data, src.bl31.size) ||
	    rtk_loader_preserves_device(next, RTK_BOOT_SIZE, old, RTK_BOOT_SIZE))
		return -EINVAL;
	return 0;
}

int rtk_install_bl33(const void *image, size_t size, const struct storage_job *job)
{
	const size_t slots[] = { RTK_FIP1_OFFSET, RTK_FIP0_OFFSET };
	struct mtd_info *mtd = boot_mtd();
	unsigned char *old, *next;
	size_t at, base, done = 0;
	int ret = -ENOMEM, i;

	if (!mtd)
		return -ENODEV;
	old = malloc_cache_aligned(RTK_BOOT_SIZE);
	next = malloc_cache_aligned(RTK_BOOT_SIZE);
	if (!old || !next)
		goto out;
	ret = -EIO;
	for (at = 0; at < RTK_BOOT_SIZE; at += TY_BLOCK)
		if (mtd_block_isbad(mtd, at))
			goto out;
	ret = rtk_mtd_read(mtd, 0, old, RTK_BOOT_SIZE);
	if (ret)
		goto out;
	ret = ty_reconstruct(image, size, old, next);
	if (ret)
		goto out;
	if (!memcmp(old, next, RTK_BOOT_SIZE)) {
		puts("BL33: identical slots, no erase needed.\n");
		goto out;
	}
	/* Check the entire backup slot before touching the primary. Write
	 * the block with the FIP table last. Never touch GPT or the tail. */
	for (i = 0; i < 2; i++) {
		base = slots[i];
		for (at = base + RTK_FIP_SIZE; at > base;) {
			at -= TY_BLOCK;
			if (memcmp(old + at, next + at, TY_BLOCK)) {
				ret = rtk_mtd_write(mtd, at, next + at, TY_BLOCK,
						    job, done, 2 * RTK_FIP_SIZE, false);
				if (ret)
					goto out;
			}
			done += TY_BLOCK;
		}
		ret = rtk_mtd_read(mtd, base, old + base, RTK_FIP_SIZE);
		if (ret || memcmp(old + base, next + base, RTK_FIP_SIZE)) {
			ret = -EIO;
			goto out;
		}
	}
	ret = rtk_mtd_read(mtd, 0, old, RTK_BOOT_SIZE);
	if (ret || memcmp(old, next, RTK_BOOT_SIZE))
		ret = -EIO;
	else
		puts("BL33: both slots verified. GPT, BL2, BL31 and tail preserved.\n");
out:
	free(next);
	free(old);
	put_mtd_device(mtd);
	return ret;
}
