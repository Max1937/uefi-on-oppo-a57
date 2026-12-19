/** @file
  Fast storage diagnostic for OPPO A57 (MSM8937).

  Counts SdMmcPassThru controllers, their slots, BlockIo handles and
  SimpleFileSystem handles.  Also writes a small summary to the A57 log
  region (0xBFFD0100) so it can be read from lk2nd fastboot:
    fastboot oem debug readl 0xBFFD0100
  without relying on the on-screen console.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/IoLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>

#include <Protocol/BlockIo.h>
#include <Protocol/SdMmcPassThru.h>
#include <Protocol/SimpleFileSystem.h>

#define DIAG_BASE  0xBFFD0100U

EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                        Status;
  EFI_HANDLE                        *Handles;
  UINTN                             Count;
  UINTN                             Index;
  UINT32                            PassThruCount;
  UINT32                            BlockIoCount;
  UINT32                            FsCount;
  UINT32                            PtSt1;
  UINT32                            PtSlot1;
  UINT32                            PtSt2;
  UINT32                            PtSlot2;
  UINT32                            BlkPresent;
  UINT32                            BlkBlockSize;
  UINT32                            BlkLastBlock;

  PassThruCount = 0;
  BlockIoCount  = 0;
  FsCount       = 0;
  PtSt1         = 0xFFFFFFFFU;
  PtSlot1       = 0xFFFFFFFFU;
  PtSt2         = 0xFFFFFFFFU;
  PtSlot2       = 0xFFFFFFFFU;
  BlkPresent    = 0xFFFFFFFFU;
  BlkBlockSize  = 0;
  BlkLastBlock  = 0;

  Print (L"=== A57 storage diagnostic ===\n");

  //
  // SdMmcPassThru controllers and their slots
  //
  Handles = NULL;
  Count   = 0;
  Status  = gBS->LocateHandleBuffer (
                   ByProtocol,
                   &gEfiSdMmcPassThruProtocolGuid,
                   NULL,
                   &Count,
                   &Handles
                   );
  if (!EFI_ERROR (Status)) {
    PassThruCount = (UINT32)Count;
    Print (L"SdMmcPassThru handles: %u\n", (UINT32)Count);
    for (Index = 0; Index < Count; Index++) {
      EFI_SD_MMC_PASS_THRU_PROTOCOL  *Pt;
      UINT8                          Slot;
      EFI_STATUS                     St;

      St = gBS->HandleProtocol (
                  Handles[Index],
                  &gEfiSdMmcPassThruProtocolGuid,
                  (VOID **)&Pt
                  );
      if (EFI_ERROR (St)) {
        Print (L"  [%u] HandleProtocol failed: %r\n", (UINT32)Index, St);
        continue;
      }

      Slot = 0xFF;
      St   = Pt->GetNextSlot (Pt, &Slot);
      Print (L"  [%u] GetNextSlot: %r slot=%u\n", (UINT32)Index, St, (UINT32)Slot);

      if (Index == 0) {
        PtSt1   = (UINT32)St;
        PtSlot1 = (UINT32)Slot;
      } else if (Index == 1) {
        PtSt2   = (UINT32)St;
        PtSlot2 = (UINT32)Slot;
      }
    }
    gBS->FreePool (Handles);
  } else {
    Print (L"SdMmcPassThru locate: %r\n", Status);
  }

  //
  // BlockIo handles
  //
  Handles = NULL;
  Count   = 0;
  Status  = gBS->LocateHandleBuffer (
                   ByProtocol,
                   &gEfiBlockIoProtocolGuid,
                   NULL,
                   &Count,
                   &Handles
                   );
  if (!EFI_ERROR (Status)) {
    BlockIoCount = (UINT32)Count;
    Print (L"BlockIo handles: %u\n", (UINT32)Count);
    for (Index = 0; Index < Count; Index++) {
      EFI_BLOCK_IO_PROTOCOL  *Blk;

      Status = gBS->HandleProtocol (
                      Handles[Index],
                      &gEfiBlockIoProtocolGuid,
                      (VOID **)&Blk
                      );
      if (EFI_ERROR (Status)) {
        continue;
      }

      Print (
        L"  [%u] present=%u blockSize=%u lastBlock=0x%lx\n",
        (UINT32)Index,
        (UINT32)(Blk->Media->MediaPresent ? 1 : 0),
        (UINT32)Blk->Media->BlockSize,
        Blk->Media->LastBlock
        );

      if (Index == 0) {
        BlkPresent   = (UINT32)(Blk->Media->MediaPresent ? 1 : 0);
        BlkBlockSize = (UINT32)Blk->Media->BlockSize;
        BlkLastBlock = (UINT32)Blk->Media->LastBlock;
      }
    }
    gBS->FreePool (Handles);
  } else {
    Print (L"BlockIo locate: %r\n", Status);
  }

  //
  // SimpleFileSystem handles
  //
  Handles = NULL;
  Count   = 0;
  Status  = gBS->LocateHandleBuffer (
                   ByProtocol,
                   &gEfiSimpleFileSystemProtocolGuid,
                   NULL,
                   &Count,
                   &Handles
                   );
  if (!EFI_ERROR (Status)) {
    FsCount = (UINT32)Count;
    Print (L"SimpleFileSystem handles: %u\n", (UINT32)Count);
    gBS->FreePool (Handles);
  } else {
    Print (L"SimpleFileSystem locate: %r\n", Status);
  }

  //
  // Summary to fixed addresses (readable with fastboot oem debug readl).
  //
  MmioWrite32 (DIAG_BASE + 0x00, PassThruCount);
  MmioWrite32 (DIAG_BASE + 0x04, BlockIoCount);
  MmioWrite32 (DIAG_BASE + 0x08, FsCount);
  MmioWrite32 (DIAG_BASE + 0x0C, PtSt1);
  MmioWrite32 (DIAG_BASE + 0x10, PtSlot1);
  MmioWrite32 (DIAG_BASE + 0x14, PtSt2);
  MmioWrite32 (DIAG_BASE + 0x18, PtSlot2);
  MmioWrite32 (DIAG_BASE + 0x1C, BlkPresent);
  MmioWrite32 (DIAG_BASE + 0x20, BlkBlockSize);
  MmioWrite32 (DIAG_BASE + 0x24, BlkLastBlock);

  Print (L"=== done ===\n");
  return EFI_SUCCESS;
}
