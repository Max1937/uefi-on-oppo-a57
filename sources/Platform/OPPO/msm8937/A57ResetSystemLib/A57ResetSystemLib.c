/** @file
  ResetSystemLib for OPPO A57 (MSM8937).

  The stock ArmSmcPsciResetSystemLib issues PSCI SYSTEM_RESET via SMC, but on
  this device that SMC does not actually reboot when booted through lk2nd
  (the SimpleInit reboot menu returns with "reset system failed").  We have
  verified that the APCS watchdog reliably resets the SoC (used by the
  default exception handler), so route all reset types through it.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/ArmLib.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/ResetSystemLib.h>

//
// APCS watchdog (MSM8937), verified against downstream watchdog_v2.c:
//   RST = 0x04 (clear), EN = 0x08 (enable), BARK = 0x10, BITE = 0x14.
//
#define A57_APCS_WDT_BASE       0x0B017000U
#define A57_WDT_RST_OFFSET      0x04U
#define A57_WDT_EN_OFFSET       0x08U
#define A57_WDT_BARK_OFFSET     0x10U
#define A57_WDT_BITE_OFFSET     0x14U

STATIC
VOID
A57WatchdogReset (
  VOID
  )
{
  //
  // Program a short countdown, clear pending reset and enable the timer.
  // This bites within a few milliseconds and reboots the whole SoC.
  //
  MmioWrite32 (A57_APCS_WDT_BASE + A57_WDT_BARK_OFFSET, 0x0000FFFFU);
  MmioWrite32 (A57_APCS_WDT_BASE + A57_WDT_BITE_OFFSET, 0x0000FFFFU);
  MmioWrite32 (A57_APCS_WDT_BASE + A57_WDT_RST_OFFSET, 1);
  MmioWrite32 (A57_APCS_WDT_BASE + A57_WDT_EN_OFFSET, 1);

  //
  // Should never get here, but keep the CPU spinning if the WDT is disabled.
  //
  CpuDeadLoop ();
}

VOID
EFIAPI
ResetCold (
  VOID
  )
{
  A57WatchdogReset ();
}

VOID
EFIAPI
ResetWarm (
  VOID
  )
{
  //
  // No warm reset on this platform - map it to a full watchdog reboot.
  //
  A57WatchdogReset ();
}

VOID
EFIAPI
ResetShutdown (
  VOID
  )
{
  //
  // No soft power-off implemented; a full reset is the safe fallback.
  //
  A57WatchdogReset ();
}

VOID
EFIAPI
ResetPlatformSpecific (
  IN UINTN  DataSize,
  IN VOID   *ResetData
  )
{
  A57WatchdogReset ();
}

VOID
EFIAPI
ResetSystem (
  IN EFI_RESET_TYPE  ResetType,
  IN EFI_STATUS      ResetStatus,
  IN UINTN           DataSize,
  IN VOID            *ResetData OPTIONAL
  )
{
  switch (ResetType) {
    case EfiResetCold:
      ResetCold ();
      break;
    case EfiResetWarm:
      ResetWarm ();
      break;
    case EfiResetShutdown:
      ResetShutdown ();
      break;
    case EfiResetPlatformSpecific:
      ResetPlatformSpecific (DataSize, ResetData);
      break;
    default:
      break;
  }

  //
  // A57WatchdogReset() never returns.  If it somehow does, spin here.
  //
  CpuDeadLoop ();
}
