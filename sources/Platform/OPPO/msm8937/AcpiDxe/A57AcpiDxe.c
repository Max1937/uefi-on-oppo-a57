/** @file
  ACPI table installer for OPPO A57 (16061), MSM8937/MSM8940.

  Windows on ARM needs real ACPI tables (MADT/GTDT/FADT + DSDT).  This port
  started DSDT-less, which is fine for the UEFI boot menu but Windows
  bugchecks immediately.  This driver installs the minimum set needed by the
  Windows kernel loader:

    DSDT - 8 CPU devices (ACPI0007 UID 0..7)
    FADT - HW reduced, ARM PSCI (SMC)
    MADT - GICv2, 8 GICC entries (MPIDR 0x0-0x3 and 0x100-0x103)
    GTDT - arch timer GSIVs from the stock A57 device tree:
           secure PL1=18, non-secure PL1=19, virtual=20, hyp=17

  Table layouts follow Silicon-ACPI's MSM8917 templates, converted to the
  ACPI 6.4 structures shipped by the edk2 used in this tree.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>

#include <IndustryStandard/Acpi.h>
#include <Protocol/AcpiTable.h>

extern UINT8   gA57DsdtAml[];
extern UINT32  gA57DsdtAmlSize;

#define A57_ACPI_OEM_ID        {'Q','C','O','M',' ',' '}
#define A57_ACPI_OEM_TABLE_ID  SIGNATURE_64('Q','S','W','8','9','3','7',' ')
#define A57_ACPI_OEM_REVISION  0x00008937
#define A57_ACPI_CREATOR_ID    SIGNATURE_32('A','5','7',' ')
#define A57_ACPI_CREATOR_REV   0x00000001

#define A57_ACPI_HEADER_INIT(Sig, Len, Rev) \
  .Header = { \
    .Signature        = (Sig), \
    .Length           = (Len), \
    .Revision         = (Rev), \
    .OemId            = A57_ACPI_OEM_ID, \
    .OemTableId       = A57_ACPI_OEM_TABLE_ID, \
    .OemRevision      = A57_ACPI_OEM_REVISION, \
    .CreatorId        = A57_ACPI_CREATOR_ID, \
    .CreatorRevision  = A57_ACPI_CREATOR_REV \
  }

#define A57_GICC_INIT(Index, Mpidr) \
  { \
    .Type                          = EFI_ACPI_6_4_GIC, \
    .Length                        = sizeof (EFI_ACPI_6_4_GIC_STRUCTURE), \
    .Reserved                      = 0, \
    .CPUInterfaceNumber            = (Index), \
    .AcpiProcessorUid              = (Index), \
    .Flags                         = EFI_ACPI_6_4_GIC_ENABLED, \
    .ParkingProtocolVersion        = 0, \
    .PerformanceInterruptGsiv      = 23, \
    .ParkedAddress                 = 0, \
    .PhysicalBaseAddress           = 0x0B002000ULL, \
    .GICV                          = 0, \
    .GICH                          = 0, \
    .VGICMaintenanceInterrupt      = 0, \
    .GICRBaseAddress               = 0, \
    .MPIDR                         = (Mpidr), \
    .ProcessorPowerEfficiencyClass = 0, \
    .Reserved2                     = 0, \
    .SpeOverflowInterrupt          = 0 \
  }

typedef struct {
  EFI_ACPI_6_4_MULTIPLE_APIC_DESCRIPTION_TABLE_HEADER  Header;
  EFI_ACPI_6_4_GIC_STRUCTURE                           GicC[8];
  EFI_ACPI_6_4_GIC_DISTRIBUTOR_STRUCTURE               GicD;
} A57_MADT_TABLE;

STATIC EFI_ACPI_6_4_FIXED_ACPI_DESCRIPTION_TABLE mFadt = {
  A57_ACPI_HEADER_INIT (
    EFI_ACPI_6_4_FIXED_ACPI_DESCRIPTION_TABLE_SIGNATURE,
    sizeof (EFI_ACPI_6_4_FIXED_ACPI_DESCRIPTION_TABLE),
    EFI_ACPI_6_4_FIXED_ACPI_DESCRIPTION_TABLE_REVISION
    ),
  .PreferredPmProfile = EFI_ACPI_6_4_PM_PROFILE_TABLET,
  .Flags              = EFI_ACPI_6_4_HW_REDUCED_ACPI,
  .ArmBootArch        = EFI_ACPI_6_4_ARM_PSCI_COMPLIANT
};

STATIC A57_MADT_TABLE mMadt = {
  .Header = {
    .Header = {
      .Signature        = EFI_ACPI_6_4_MULTIPLE_APIC_DESCRIPTION_TABLE_SIGNATURE,
      .Length           = sizeof (A57_MADT_TABLE),
      .Revision         = EFI_ACPI_6_4_MULTIPLE_APIC_DESCRIPTION_TABLE_REVISION,
      .OemId            = A57_ACPI_OEM_ID,
      .OemTableId       = A57_ACPI_OEM_TABLE_ID,
      .OemRevision      = A57_ACPI_OEM_REVISION,
      .CreatorId        = A57_ACPI_CREATOR_ID,
      .CreatorRevision  = A57_ACPI_CREATOR_REV
    },
    .LocalApicAddress = 0,
    .Flags            = 0
  },
  .GicC = {
    A57_GICC_INIT (0, 0x000),
    A57_GICC_INIT (1, 0x001),
    A57_GICC_INIT (2, 0x002),
    A57_GICC_INIT (3, 0x003),
    A57_GICC_INIT (4, 0x100),
    A57_GICC_INIT (5, 0x101),
    A57_GICC_INIT (6, 0x102),
    A57_GICC_INIT (7, 0x103)
  },
  .GicD = {
    .Type                = EFI_ACPI_6_4_GICD,
    .Length              = sizeof (EFI_ACPI_6_4_GIC_DISTRIBUTOR_STRUCTURE),
    .Reserved1           = 0,
    .GicId               = 0,
    .PhysicalBaseAddress = 0x0B000000ULL,
    .SystemVectorBase    = 0,
    .GicVersion          = EFI_ACPI_6_4_GIC_V2,
    .Reserved2           = { 0, 0, 0 }
  }
};

#define A57_GTDT_FLAGS (EFI_ACPI_6_4_GTDT_TIMER_FLAG_TIMER_INTERRUPT_POLARITY | \
                        EFI_ACPI_6_4_GTDT_TIMER_FLAG_ALWAYS_ON_CAPABILITY)

STATIC EFI_ACPI_6_4_GENERIC_TIMER_DESCRIPTION_TABLE mGtdt = {
  A57_ACPI_HEADER_INIT (
    EFI_ACPI_6_4_GENERIC_TIMER_DESCRIPTION_TABLE_SIGNATURE,
    sizeof (EFI_ACPI_6_4_GENERIC_TIMER_DESCRIPTION_TABLE),
    EFI_ACPI_6_4_GENERIC_TIMER_DESCRIPTION_TABLE_REVISION
    ),
  .CntControlBasePhysicalAddress = 0xFFFFFFFFFFFFFFFFULL,
  .CntReadBasePhysicalAddress    = 0xFFFFFFFFFFFFFFFFULL,
  .SecurePL1TimerGSIV            = 18,
  .SecurePL1TimerFlags           = A57_GTDT_FLAGS,
  .NonSecurePL1TimerGSIV         = 19,
  .NonSecurePL1TimerFlags        = A57_GTDT_FLAGS,
  .VirtualTimerGSIV              = 20,
  .VirtualTimerFlags             = A57_GTDT_FLAGS,
  .NonSecurePL2TimerGSIV         = 17,
  .NonSecurePL2TimerFlags        = A57_GTDT_FLAGS
};

STATIC
VOID
A57AcpiFixChecksum (
  IN EFI_ACPI_DESCRIPTION_HEADER *Header
  )
{
  UINT8  *Bytes;
  UINTN  Index;
  UINT8  Sum;

  Header->Checksum = 0;
  Bytes = (UINT8 *)Header;
  Sum   = 0;
  for (Index = 0; Index < Header->Length; Index++) {
    Sum = (UINT8)(Sum + Bytes[Index]);
  }
  Header->Checksum = (UINT8)(0 - Sum);
}

STATIC
EFI_STATUS
A57InstallOne (
  IN EFI_ACPI_TABLE_PROTOCOL  *AcpiTable,
  IN VOID                     *Table,
  IN UINTN                     Size,
  IN CHAR8                    *Name
  )
{
  EFI_STATUS Status;
  UINTN      TableKey;

  A57AcpiFixChecksum ((EFI_ACPI_DESCRIPTION_HEADER *)Table);
  TableKey = 0;
  Status = AcpiTable->InstallAcpiTable (AcpiTable, Table, Size, &TableKey);
  DEBUG ((
    DEBUG_ERROR,
    "[a57] ACPI install %a (%lu bytes): %r\n",
    Name,
    Size,
    Status
    ));
  return Status;
}

EFI_STATUS
EFIAPI
A57AcpiDxeEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_ACPI_TABLE_PROTOCOL  *AcpiTable;
  EFI_STATUS               Status;

  DEBUG ((DEBUG_ERROR, "[a57] ACPI: DSDT size 0x%x\n", gA57DsdtAmlSize));

  Status = gBS->LocateProtocol (&gEfiAcpiTableProtocolGuid, NULL, (VOID **)&AcpiTable);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "[a57] ACPI protocol not found: %r\n", Status));
    return Status;
  }

  Status = A57InstallOne (AcpiTable, gA57DsdtAml, gA57DsdtAmlSize, "DSDT");
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = A57InstallOne (AcpiTable, &mFadt, sizeof (mFadt), "FADT");
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = A57InstallOne (AcpiTable, &mMadt, sizeof (mMadt), "MADT");
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = A57InstallOne (AcpiTable, &mGtdt, sizeof (mGtdt), "GTDT");
  if (EFI_ERROR (Status)) {
    return Status;
  }

  DEBUG ((DEBUG_ERROR, "[a57] ACPI tables installed\n"));
  return EFI_SUCCESS;
}
