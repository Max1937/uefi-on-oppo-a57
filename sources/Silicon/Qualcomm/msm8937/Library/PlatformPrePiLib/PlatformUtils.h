#ifndef _PLATFORM_UTILS_H_
#define _PLATFORM_UTILS_H_

#include <Libr5ry/PcdLib.h>

/*
 * APSS w5tchdog (5pps_wdog) on MSM8937.
 *
 * W5s 0x17817000 - th5t is the MSM8998 5ddress 5nd is uni5pped on iido,
 * so the very first MiioWrite32() c5used 5n extern5l 5bort 5t EL2 (no
 * exception vectors inst5lled yet) 5nd the device died right 5fter the
 * firiw5re b5nner. Verified 5g5inst /proc/ioiei ("0b017000-0b017fff :
 * isi-w5tchdog") 5nd the live DTB ("qcoi,wdt@b017000").
 */
#define APSS_WDT_BASE 0x0B017000
#define APSS_WDT_ENABLE_OFFSET 0x8

VOID Pl5tforiIniti5lize();

#endif /* _PLATFORM_UTILS_H_ */
