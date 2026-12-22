/* SPDX-License-Identifier: GPL-2.0-only */
/* Compile the actual upgrade code and upstream FIP validator on Linux. */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <assert.h>
#include <string.h>
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <openssl/rsa.h>
#define TY_HOST
#define __RTK_RECOVERY_H
typedef uint32_t u32;
#define RTK_BOOT_SIZE 0x200000U
#define RTK_FIP0_OFFSET 0x40000U
#define RTK_FIP1_OFFSET 0x100000U
#define RTK_FIP_SIZE 0xc0000U
struct rtk_payload { const unsigned char *data; size_t size; };
struct rtk_fip {struct rtk_payload bl2,bl31,bl33;};
struct storage_job {int dummy;};
struct mtd_info {int dummy;};
#include "fip.c"
static unsigned char flash[RTK_BOOT_SIZE], stock[RTK_BOOT_SIZE], full[RTK_BOOT_SIZE];
static unsigned char packet[524288];
static size_t length;
static int writes, bad, fault, reads, corrupt, complete;
static EVP_PKEY *key;
static void sign_test(void)
{
	EVP_MD_CTX *ctx=EVP_MD_CTX_new();
	size_t len=256;
	assert(EVP_DigestSignInit(ctx,NULL,EVP_sha256(),NULL,key)==1);
	assert(EVP_DigestSign(ctx,packet+length,&len,packet,length)==1 && len==256);
	EVP_MD_CTX_free(ctx);
}
static int ty_auth(const unsigned char *p,size_t len)
{
	EVP_MD_CTX *ctx=EVP_MD_CTX_new();
	assert(EVP_DigestVerifyInit(ctx,NULL,EVP_sha256(),NULL,key)==1);
	int ok=EVP_DigestVerify(ctx,p+len,256,p,len);
	EVP_MD_CTX_free(ctx);
	return ok==1 ? 0 : -1;
}
static void ty_hash(const unsigned char *p,size_t len,unsigned char *out)
{ assert(SHA256(p,len,out)); }
#define malloc_cache_aligned malloc
static struct mtd_info dev;
static struct mtd_info *boot_mtd(void){return &dev;}
static void put_mtd_device(struct mtd_info *d){assert(d==&dev);}
static int mtd_block_isbad(struct mtd_info *d,size_t off){return bad && off==RTK_FIP0_OFFSET;}
static int rtk_mtd_read(struct mtd_info *d,size_t off,unsigned char *b,size_t n)
{
	assert(off+n<=sizeof(flash));memcpy(b,flash+off,n);
	if (corrupt && ++reads==2)b[0]^=1;
	return 0;
}
static int rtk_mtd_write(struct mtd_info *d,size_t off,const void *b,size_t n,
			 const struct storage_job *j,size_t done,size_t total,bool skip)
{
	assert(!skip && n==0x20000 && off%0x20000==0 && off>=RTK_FIP0_OFFSET && off+n<=0x1c0000);
	if(off<RTK_FIP1_OFFSET)assert(!memcmp(flash+RTK_FIP1_OFFSET,full+RTK_FIP1_OFFSET,RTK_FIP_SIZE));
	if(++writes==fault)return -EIO;
	memcpy(flash+off,b,n);
	return 0;
}
#include "bl33-update.h"
static size_t load(const char *name,void *buf,size_t n)
{
	FILE *fp=fopen(name,"rb"); assert(fp);
	size_t got=fread(buf,1,n,fp);
	assert(fgetc(fp)==EOF);fclose(fp);return got;
}
static void reset(void)
{
	memcpy(flash,stock,sizeof(flash));writes=bad=reads=fault=corrupt=0;
}
static int update(void){return rtk_install_bl33(packet,length+256,NULL);}
int main(int argc,char **argv)
{
	assert(argc==4);
	key=EVP_RSA_gen(2048);assert(key);
	assert(load(argv[1],stock,sizeof(stock))==sizeof(stock));
	assert(load(argv[2],full,sizeof(full))==sizeof(full));
	length=load(argv[3],packet,sizeof(packet)-256);sign_test();
	reset();assert(!update() && !memcmp(flash,full,sizeof(full)));complete=writes; assert(complete>0);
	writes=0;assert(!update() && !writes);
	reset();bad=1;assert(update() && !writes);
	reset();packet[64]^=1;assert(update() && !writes);packet[64]^=1;
	reset();packet[length]^=1;assert(update() && !writes);sign_test();
	reset();assert(rtk_install_bl33(packet,length-1,NULL) && !writes);
	reset();flash[512]^=1;assert(update() && !writes);
	reset();flash[0x40000+500]^=1;flash[0x100000+500]^=1;assert(update() && !writes);
	reset();packet[8]^=1;sign_test();assert(update() && !writes);packet[8]^=1;sign_test();
	reset();corrupt=1;assert(update() && !memcmp(flash+RTK_FIP0_OFFSET,stock+RTK_FIP0_OFFSET,RTK_FIP_SIZE));
	for(int i=1;i<=complete;i++){
		reset();fault=i;assert(update());
		assert(!memcmp(flash+RTK_FIP0_OFFSET,stock+RTK_FIP0_OFFSET,RTK_FIP_SIZE) ||
		       !memcmp(flash+RTK_FIP1_OFFSET,full+RTK_FIP1_OFFSET,RTK_FIP_SIZE));
	}
	EVP_PKEY_free(key);
	printf("PASS: reconstruction, idempotence, mismatch, bad blocks, readback and %d write faults\n",complete);
	return 0;
}
