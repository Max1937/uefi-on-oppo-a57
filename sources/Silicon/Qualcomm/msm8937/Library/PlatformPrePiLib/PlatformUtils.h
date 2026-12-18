#ifndef _PLATFORM_UTILS_H_
#define _PLATFORM_UTILS_H_

#include <Library/PcdLib.h>

/*
 * APSS watchdog (apps_wdog) on MSM8937/MSM8940.
 *
 * Register offsets taken from the downstream MSM8937 kernel driver
 * (blueyfish/android_kernel_oppo_msm8937 lineage-22.1,
 *  drivers/soc/qcom/watchdog_v2.c):
 *
 *   WDT0_RST        0x04   write 1 to pet
 *   WDT0_EN         0x08   write 1 to enable, 0 to disable
 *   WDT0_STS        0x0C
 *   WDT0_BARK_TIME  0x10
 *   WDT0_BITE_TIME  0x14
 *
 * Base address 0x0B017000 from msm8937.dtsi ("qcom,wdt@b017000").
 */
#define APSS_WDT_BASE            0x0B017000
#define APSS_WDT_RESET_OFFSET    0x04
#define APSS_WDT_ENABLE_OFFSET   0x08
#define APSS_WDT_BARK_OFFSET     0x10
#define APSS_WDT_BITE_OFFSET     0x14


/*
 * A57 boot stage log (persisted across the watchdog reset).
 * Location: lk2nd ramoops region = scratch (0xA0100000) + 511 MiB - 512 KiB.
 * Read back from lk2nd fastboot:
 *   fastboot oem ramoops raw    -> fastboot get_staged ramoops.bin
 * or directly:
 *   fastboot oem debug readq 0xBFFF8008   (last stage number)
 */
#define A57_LOG_BASE    0xBFFF8000ULL
#define A57_LOG_MAGIC   0x3130474F4C373541ULL   /* "A57LOG01" */

VOID A57LogStage (IN UINT64 Stage);

VOID PlatformInitialize();

#endif /* _PLATFORM_UTILS_H_ */