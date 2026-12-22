/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef uint32_t u32;
typedef uint16_t u16;
#define BIT(n) (1U<<(n))
#define PER_MDIO_CFG 0
#define PER_MDIO_ADDR 1
#define PER_MDIO_WRDATA 2
#define TYFZA1_HWREV_ASIC 1
static u32 regs[3];
static int hwrev, sample, step, scenario, elapsed;
static void tyfza1_hwrev(void) {}
static u32 readl(unsigned i) {return regs[i];}
static void writel(u32 val, unsigned i) {regs[i]=val;}
static void udelay(int us) {elapsed+=us;}
static int rtl9617c_mdio_transfer(u32 addr, u16 val, bool rd)
{
	static const u32 cmd[]={0x100f,0x110f,0x940f,0x950f};
	static const u16 data[]={0x44,0x80c0,0,0};
	assert(addr==cmd[step] && val==data[step] && rd==(step>=2));
	assert(regs[0]==0x180011);
	regs[1]=addr;
	if(!rd)regs[2]=val;
	if(scenario==5 && step==3)return -1;
	step=(step+1)%4;
	if(!step)sample++;
	if(step!=3)return 0;
	switch(scenario){
	case 0:return 0x9690;
	case 1:return sample>=19 ? 0x9690 : 0xffff;
	case 2:return 0xffff;
	case 3:return 0;
	case 4:return sample==0 ? 0x9690 : 0x1234;
	case 5:return 0x9690;
	default:return 0x9691;
	}
}
#include "umm-probe.h"
int main(void)
{
	for(int strap=0;strap<8;strap++)
	for(scenario=0;scenario<7;scenario++){
		regs[0]=0xaabb0011; regs[1]=3;regs[2]=42;
		hwrev=(strap==6);
		elapsed=sample=step=0;
		tyfza1_confirm_hwrev();
		assert(hwrev==(strap==6 || scenario<2));
		assert(regs[0]==0xaabb0011 && regs[1]==3 && regs[2]==42);
		assert(elapsed<=1001000);
	}
	puts("56 U-Boot identification tests passed");
	return 0;
}
