/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <libfdt.h>

typedef uint64_t u64;
typedef int64_t s64;
typedef uint32_t u32;
typedef uint16_t u16;
#define __init
#define __initdata
#define __initconst
#define __iomem
#define __aligned(n) __attribute__((aligned(n)))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define pr_info(...) do { } while (0)
#define pr_crit(...) do { } while (0)
#define cpu_relax() do { } while (0)
#define read_sysreg(name) test_read_##name()

static u64 test_read_cntpct_el0(void);
static u64 test_read_cntfrq_el0(void);
static void *early_ioremap(u64 physical, size_t size);
static void early_iounmap(void *address, size_t size);
static u32 readl(const void *address);
static void writel(u32 value, void *address);
