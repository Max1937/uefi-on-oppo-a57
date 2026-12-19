## @file
#
#  OPPO A57 (a57) platform description.
#  SoC-level definitions live in Platform/Qualcomm/msm8937/msm8937.dsc;
#  this file only adds device specific PCD overrides.
#
#  SPDX-License-Identifier: BSD-2-Clause-Patent
#
##

[Defines]
  VENDOR_NAME                    = OPPO
  PLATFORM_NAME                  = a57
  PLATFORM_GUID                  = c1e77a3c-9e42-4a1f-8b7d-2f5a6d9e0b31
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010019
  OUTPUT_DIRECTORY               = Build/$(PLATFORM_NAME)
  SUPPORTED_ARCHITECTURES        = AARCH64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT
  FLASH_DEFINITION               = Platform/Qualcomm/msm8937/msm8937.fdf
  DEVICE_DXE_FV_COMPONENTS       = Platform/OPPO/msm8937/a57.fdf.inc

!include Platform/Qualcomm/msm8937/msm8937.dsc

[BuildOptions.common]
  GCC:*_*_AARCH64_CC_FLAGS = -DENABLE_SIMPLE_INIT

[PcdsFixedAtBuild.common]
  # 5.0" 720x1280, framebuffer is lk2nd cont_splash at 0x90001000
  gQcomTokenSpaceGuid.PcdMipiFrameBufferWidth|720
  gQcomTokenSpaceGuid.PcdMipiFrameBufferHeight|1280

  # lk2nd leaves the panel scanning a 24bpp RGB888 buffer (stride 2160),
  # which matches the OPPO 16061 DTS panel description (720x1280 24bpp).
  gQcomTokenSpaceGuid.PcdMipiFrameBufferPixelBpp|24|UINT32|0x0000a403
  gQcomTokenSpaceGuid.PcdMipiFrameBufferVisibleWidth|720|UINT32|0x0000a404
  gQcomTokenSpaceGuid.PcdMipiFrameBufferVisibleHeight|1280|UINT32|0x0000a405

  gRenegadePkgTokenSpaceGuid.PcdDeviceVendor|"OPPO"
  gRenegadePkgTokenSpaceGuid.PcdDeviceProduct|"OPPO A57"
  gRenegadePkgTokenSpaceGuid.PcdDeviceCodeName|"a57"

  # Simple Init
  gSimpleInitTokenSpaceGuid.PcdGuiDefaultDPI|280

[Components.common]
  # Volume-Up button -> SimpleTextIn (short press = Down, long press = Enter)
  Platform/OPPO/msm8937/ButtonsDxe/ButtonsDxe.inf

  #
  # eMMC: our platform driver registers SDCC1's SDHCI window as a
  # non-discoverable PCI device; the generic EDK2 stack does the rest.
  #
  Platform/OPPO/msm8937/SdhcPlatformDxe/SdhcPlatformDxe.inf
  MdeModulePkg/Bus/Pci/NonDiscoverablePciDeviceDxe/NonDiscoverablePciDeviceDxe.inf
  MdeModulePkg/Bus/Pci/SdMmcPciHcDxe/SdMmcPciHcDxe.inf
  MdeModulePkg/Bus/Sd/EmmcDxe/EmmcDxe.inf
  # microSD card bus driver (SDHCI pass-thru -> BlockIo/FAT)
  MdeModulePkg/Bus/Sd/SdDxe/SdDxe.inf

  # eMMC bring-up diagnostic application (invoked from startup.nsh)
  Platform/OPPO/msm8937/MmcProbe/MmcProbe.inf

  # fast storage diagnostic app (writes summary to 0xBFFD0100)
  Platform/OPPO/msm8937/A57SdDiag/A57SdDiag.inf

  # Minimal ACPI tables (DSDT/FADT/MADT/GTDT) for Windows on ARM
  Platform/OPPO/msm8937/AcpiDxe/A57AcpiDxe.inf

  # Goodix GT1x touchscreen -> EFI_ABSOLUTE_POINTER_PROTOCOL
  Platform/OPPO/msm8937/GoodixTouchDxe/GoodixTouchDxe.inf
