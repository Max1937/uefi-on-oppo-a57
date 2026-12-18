// Pi.c: Entry point for SEC(Security).
//
// [a57] instrumented with stage markers (M0..M10) printed at EFI_D_ERROR
// level so that they survive both RELEASE and DEBUG builds. Boot bring-up
// aid only; remove once the platform is stable.

#include <PiPei.h>
#include <Pi/PiBootMode.h>

#include <Library/PrePiLib.h>
#include <Library/PrintLib.h>
#include <Library/PrePiHobListPointerLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/PlatformPrePiLib.h>

#include <Ppi/GuidedSectionExtraction.h>

#include "Pi.h"

extern VOID A57LogStage (IN UINT64 Stage);

#define IS_XIP()  (((UINT64)FixedPcdGet64 (PcdFdBaseAddress) > mSystemMemoryEnd) ||\
                  ((FixedPcdGet64 (PcdFdBaseAddress) + FixedPcdGet32 (PcdFdSize)) <= FixedPcdGet64 (PcdSystemMemoryBase)))

UINT64  mSystemMemoryEnd = FixedPcdGet64 (PcdSystemMemoryBase) +
                           FixedPcdGet64 (PcdSystemMemorySize) - 1;

VOID EFIAPI ProcessLibraryConstructorList(VOID);

VOID
PrePiMain(
  IN VOID *StackBase,
  IN UINTN StackSize
  )
{

  EFI_HOB_HANDOFF_INFO_TABLE *HobList;
  EFI_STATUS                  Status;

  UINTN MemoryBase     = 0;
  UINTN MemorySize     = 0;
  UINTN UefiMemoryBase = 0;
  UINTN UefiMemorySize = 0;

  A57LogStage (11);
  DEBUG((EFI_D_ERROR, "[a57] M0 enter PrePiMain, EL=%d\n", (UINT32)ArmReadCurrentEL()));

  // Architecture-specific initialization
  // Enable Floating Point
  ArmEnableVFP();
  A57LogStage (50);
  DEBUG((EFI_D_ERROR, "[a57] M1 vfp ok\n"));

  if (ArmReadCurrentEL() == AARCH64_EL2) {
    A57LogStage (51);
    DEBUG((EFI_D_ERROR, "[a57] M2 at EL2, setting HCR/CnthCtl\n"));
    // Trap General Exceptions. All exceptions that would be routed to EL1 are routed to EL2
    ArmWriteHcr(ARM_HCR_TGE);

    /* Enable Timer access for non-secure EL1 and EL0
       The cnthctl_el2 register bits are architecturally
       UNKNOWN on reset.
       Disable event stream as it is not in use at this stage
    */
    ArmWriteCntHctl(CNTHCTL_EL2_EL1PCTEN | CNTHCTL_EL2_EL1PCEN);
    A57LogStage (52);
    DEBUG((EFI_D_ERROR, "[a57] M3 hcr/cnthctl ok\n"));
  }

  /* Enable program flow prediction, if supported */
  ArmEnableBranchPrediction();
  A57LogStage (53);
  DEBUG((EFI_D_ERROR, "[a57] M4 branchpred ok\n"));

  // Declare UEFI region
  MemoryBase     = FixedPcdGet32(PcdSystemMemoryBase);
  MemorySize     = FixedPcdGet32(PcdSystemMemorySize);
  UefiMemoryBase = FixedPcdGet32(PcdUefiMemPoolBase);
  UefiMemorySize = FixedPcdGet32(PcdUefiMemPoolSize);
  StackBase      = (VOID *)(UefiMemoryBase + UefiMemorySize - StackSize);

  DEBUG(
      (EFI_D_ERROR,
       A57LogStage (54);
       "[a57] M5 mem: base=0x%llx size=0x%llx pool=0x%llx poolsz=0x%llx stack=0x%llx stacksz=0x%llx\n",
       (UINT64)MemoryBase, (UINT64)MemorySize, (UINT64)UefiMemoryBase,
       (UINT64)UefiMemorySize, (UINT64)(UINTN)StackBase, (UINT64)StackSize));

  // Set up HOB
  HobList = HobConstructor(
      (VOID *)UefiMemoryBase, UefiMemorySize, (VOID *)UefiMemoryBase,
      StackBase);
  A57LogStage (55);
  DEBUG((EFI_D_ERROR, "[a57] M6 hob ok\n"));

  PrePeiSetHobList (HobList);

  // Invalidate cache
  A57LogStage (56);
  DEBUG((EFI_D_ERROR, "[a57] M7 invalidating FD cache\n"));
  InvalidateDataCacheRange(
      (VOID *)(UINTN)PcdGet64(PcdFdBaseAddress), PcdGet32(PcdFdSize));
  A57LogStage (57);
  DEBUG((EFI_D_ERROR, "[a57] M8 cache invalidated\n"));

  // Initialize MMU
  A57LogStage (58);
  DEBUG((EFI_D_ERROR, "[a57] M9 MemoryPeim in\n"));
  Status = MemoryPeim(UefiMemoryBase, UefiMemorySize);
  A57LogStage (Status == 0 ? 13 : 12);
  DEBUG((EFI_D_ERROR, "[a57] M10 MemoryPeim out: %r\n", Status));
  ASSERT_EFI_ERROR (Status);

  // Add HOBs
  BuildStackHob ((UINTN)StackBase, StackSize);

  // TODO: Call CpuPei as a library
  BuildCpuHob (ArmGetPhysicalAddressBits (), PcdGet8 (PcdPrePiCpuIoSize));

  // Set the Boot Mode
  SetBootMode (BOOT_WITH_DEFAULT_SETTINGS);

  // Initialize Platform HOBs (CpuHob and FvHob)
  A57LogStage (59);
  DEBUG((EFI_D_ERROR, "[a57] M11 PlatformPeim in\n"));
  Status = PlatformPeim();
  A57LogStage (14);
  DEBUG((EFI_D_ERROR, "[a57] M12 PlatformPeim out: %r\n", Status));
  ASSERT_EFI_ERROR (Status);

  // Now, the HOB List has been initialized, we can register performance information
  // PERF_START (NULL, "PEI", NULL, StartTimeStamp);

  // SEC phase needs to run library constructors by hand.
  A57LogStage (60);
  DEBUG((EFI_D_ERROR, "[a57] M13 constructors in\n"));
  ProcessLibraryConstructorList();
  A57LogStage (61);
  DEBUG((EFI_D_ERROR, "[a57] M14 constructors out\n"));

  // Assume the FV that contains the SEC (our code) also contains a compressed FV.
  A57LogStage (62);
  DEBUG((EFI_D_ERROR, "[a57] M15 DecompressFirstFv in\n"));
  Status = DecompressFirstFv();
  A57LogStage (15);
  DEBUG((EFI_D_ERROR, "[a57] M16 DecompressFirstFv out: %r\n", Status));
  ASSERT_EFI_ERROR (Status);

  // Load the DXE Core and transfer control to it
  A57LogStage (16);
  DEBUG((EFI_D_ERROR, "[a57] M17 LoadDxeCoreFromFv in\n"));
  Status = LoadDxeCoreFromFv(NULL, 0);
  A57LogStage (17);
  DEBUG((EFI_D_ERROR, "[a57] M18 LoadDxeCoreFromFv out: %r (should never return)\n", Status));
  ASSERT_EFI_ERROR (Status);
}

VOID
CEntryPoint(
  IN VOID *StackBase,
  IN UINTN StackSize
  )
{
  // Do platform specific initialization here
  A57LogStage (4);
  DEBUG((EFI_D_ERROR, "[a57] CEntryPoint in\n"));
  PlatformInitialize();
  A57LogStage (10);
  DEBUG((EFI_D_ERROR, "[a57] PlatformInitialize returned\n"));

  // Goto primary Main.
  PrePiMain(StackBase, StackSize);

  // DXE Core should always load and never return
  ASSERT(FALSE);
}

VOID
SecondaryCEntryPoint(
  IN  UINTN  MpId
  )
{
  // We must never get into this function on UniCore system
  ASSERT(FALSE);
}
