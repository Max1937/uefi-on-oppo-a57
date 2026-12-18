#ifndef _PLATFORM_UTILS_H_
#define _PLATFORM_UTILS_H_

#include <Library/PcdLib.h>

/*
 * APSS watchdog (apps_wdog) on MSM8937/MSM8940.
 *
 * Verified against msm8937.dtsi ("qcom,wdt@b017000", reg = 0xb017000 0x1000)
 * and the OPPO 16061 DTB. The old MSM8998 address 0x17817000 is unmapped on
 * this SoC and aborts immediately.
 *
 * Register offsets (Qualcomm APCS WDT):
 *   +0x00  WDT0_RST        write 1 to pet
 *   +0x04  WDT0_BARK_VAL   bark timeout
 *   +0x08  WDT0_BITE_VAL   bite timeout
 *   +0x0C  WDT0_EN         enable
 */
#define APSS_WDT_BASE            0x0B017000
#define APSS_WDT_RESET_OFFSET    0x00
#define APSS_WDT_BARK_OFFSET     0x04
#define APSS_WDT_BITE_OFFSET     0x08
#define APSS_WDT_ENABLE_OFFSET   0x0C

VOID PlatformInitialize();

#endif /* _PLATFORM_UTILS_H_ */