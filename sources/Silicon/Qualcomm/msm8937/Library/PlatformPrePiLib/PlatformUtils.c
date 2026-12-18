/*
 * PlatformUtils.c for OPPO A57 (16061), MSM8937/MSM8940.
 *
 * Framebuffer facts from the OPPO 16061 DTS:
 *   720x1280, 24bpp RGB888 packed, cont_splash_mem at 0x90000000.
 * lk2nd sets up the panel and leaves it scanning, so we only write pixels.
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 */

#include <Library/PcdLib.h>
#include <Library/ArmLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/HobLib.h>
#include <Library/SerialPortLib.h>
#include <Library/PrintLib.h>
#include <Library/BaseLib.h>
#include <Library/MemoryMapHelperLib.h>
#include <Library/PlatformPrePiLib.h>
#include <Library/CacheMaintenanceLib.h>

#include "PlatformUtils.h"

STATIC
UINTN
FrameBufferBytesPerPixel (
  VOID
  )
{
  UINT32 Bpp = FixedPcdGet32 (PcdMipiFrameBufferPixelBpp);

  if (Bpp == 0) {
    Bpp = 32;
  }

  return (Bpp + 7) / 8;
}

/*
 * Fill NumRows rows starting at StartRow with Color (0x00RRGGBB).
 * Writes packed B,G,R bytes so it matches the 24bpp scanout format.
 */
STATIC
VOID
FrameBufferFillRows (
  IN UINTN  StartRow,
  IN UINTN  NumRows,
  IN UINT32 Color
  )
{
  UINT8  *Fb;
  UINTN  Width;
  UINTN  Height;
  UINTN  BytesPerPixel;
  UINTN  Row;
  UINTN  Col;
  UINT8  B;
  UINT8  G;
  UINT8  R;

  Fb           = (UINT8 *)(UINTN)FixedPcdGet32 (PcdMipiFrameBufferAddress);
  Width        = FixedPcdGet32 (PcdMipiFrameBufferWidth);
  Height       = FixedPcdGet32 (PcdMipiFrameBufferHeight);
  BytesPerPixel = FrameBufferBytesPerPixel ();

  if (StartRow >= Height) {
    return;
  }

  if (StartRow + NumRows > Height) {
    NumRows = Height - StartRow;
  }

  B = (UINT8)((Color >> 16) & 0xFF);
  G = (UINT8)((Color >> 8) & 0xFF);
  R = (UINT8)(Color & 0xFF);

  for (Row = StartRow; Row < StartRow + NumRows; Row++) {
    UINT8 *Line = Fb + Row * Width * BytesPerPixel;

    for (Col = 0; Col < Width; Col++) {
      UINT8 *Pix = Line + Col * BytesPerPixel;

      if (BytesPerPixel == 4) {
        Pix[0] = B;
        Pix[1] = G;
        Pix[2] = R;
        Pix[3] = 0xFF;
      } else {
        Pix[0] = B;
        Pix[1] = G;
        Pix[2] = R;
      }
    }
  }

  WriteBackInvalidateDataCacheRange (
    (VOID *)(Fb + StartRow * Width * BytesPerPixel),
    NumRows * Width * BytesPerPixel
    );
}

VOID
A57LogStage (
  IN UINT64  Stage
  )
{
  volatile UINT64  *Log;

  Log    = (volatile UINT64 *)(UINTN)A57_LOG_BASE;
  Log[0] = A57_LOG_MAGIC;
  Log[1] = Stage;
  WriteBackDataCacheRange ((VOID *)(UINTN)A57_LOG_BASE, 64);
}
VOID
ClearScreenBlack (
  VOID
  )
{
  FrameBufferFillRows (0, FixedPcdGet32 (PcdMipiFrameBufferHeight), 0x000000);
}

VOID
EarlyPaintCheckpoint (
  IN UINTN  StartRow,
  IN UINTN  NumRows,
  IN UINT32 Color
  )
{
  FrameBufferFillRows (StartRow, NumRows, Color);
}

VOID
InitializeSharedUartBuffers (
  VOID
  )
{
  UINTN *pFbConPosition;

  pFbConPosition = (UINTN *)(UINTN)(
    FixedPcdGet32 (PcdMipiFrameBufferAddress) +
    FixedPcdGet32 (PcdMipiFrameBufferWidth) *
    FixedPcdGet32 (PcdMipiFrameBufferHeight) *
    FrameBufferBytesPerPixel ()
    );

  *(pFbConPosition + 0) = 0;
  *(pFbConPosition + 1) = 0;
}

VOID
UartInit (
  VOID
  )
{
  SerialPortInitialize ();

  InitializeSharedUartBuffers ();

  DEBUG ((EFI_D_ERROR, "\nRenegade Project edk2-msm (AArch64)\n"));
  DEBUG ((EFI_D_ERROR, "Firmware OPPO A57 [%a %a]\n\n", __TIME__, __DATE__));
}

VOID
SetWatchdogState (
  IN BOOLEAN  Enable
  )
{
  MmioWrite32 (APSS_WDT_BASE + APSS_WDT_ENABLE_OFFSET, Enable ? 1 : 0);
}

VOID
PlatformInitialize (
  VOID
  )
{
  A57LogStage (5);

  //
  // 1. Disable the APCS hardware watchdog (0x0B017000).
  //
  MmioWrite32 (APSS_WDT_BASE + APSS_WDT_BARK_OFFSET, 0xFFFFFFFF);
  MmioWrite32 (APSS_WDT_BASE + APSS_WDT_BITE_OFFSET, 0xFFFFFFFF);
  SetWatchdogState (FALSE);
  MmioWrite32 (APSS_WDT_BASE + APSS_WDT_RESET_OFFSET, 1);
  A57LogStage (6);

  //
  // 2. Clear the 720x1280 24bpp splash buffer.
  //
  ClearScreenBlack ();
  A57LogStage (7);

  //
  // 3. Status indicator: rows 0-6 green (PrePi live).
  //
  EarlyPaintCheckpoint (0, 6, 0x0000FF00);
  A57LogStage (8);

  //
  // 4. Initialize the console.
  //
  UartInit ();
  A57LogStage (9);
}