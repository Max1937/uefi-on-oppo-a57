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

[Packages]
  MSM8909Pkg/MSM8909Pkg.dec
  MSM8909Pkg/Library/MicroLibC/MicroLibC.dec

[LibraryClasses.common]
  ClockLib|MSM8909Pkg/Drivers/ClockDxe/ClockImplLib.inf
  GpioTlmmLib|MSM8909Pkg/Drivers/GpioTlmmDxe/GpioTlmmImplLib.inf
  QcomPlatformClockInitLib|MSM8909Pkg/Library/QcomPlatformClockInitLib/QcomPlatformClockInitLib.inf
  QcomPlatformMmcLib|MSM8909Pkg/Library/PlatformMmcLib/QcomPlatformMmcLib.inf
  QcomPlatformMmcClockOverrideLib|MSM8909Pkg/Library/QcomPlatformMmcClockOverrideLib/QcomPlatformMmcClockOverrideLib.inf
  QcomTargetMmcSdhciLib|MSM8909Pkg/Library/TargetMmcSdhciLib/QcomTargetMmcSdhciLib.inf
  LcmLib|MSM8909Pkg/Library/LcmLib/LcmLib.inf
  MallocLib|MSM8909Pkg/Library/MallocLib/MallocLib.inf
  InterruptsLib|MSM8909Pkg/Library/InterruptsLib/InterruptsLib.inf
  MicroLibC|MSM8909Pkg/Library/MicroLibC/MicroLibC.inf
  StrLib|MSM8909Pkg/Library/StrLib/StrLib.inf

  # Use APCS watchdog for reset (PSCI SYSTEM_RESET does not reboot via lk2nd)
  ResetSystemLib|Platform/OPPO/msm8937/A57ResetSystemLib/A57ResetSystemLib.inf

[PcdsFeatureFlag.common]
  gA57MmcTokenSpaceGuid.PcdMmcHs200Caps|FALSE

[BuildOptions.common]
  GCC:*_*_AARCH64_CC_FLAGS = -DENABLE_SIMPLE_INIT -Wno-pointer-to-int-cast -Wno-int-conversion -Wno-overflow -Wno-unused-value -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-sign-compare -Wno-pointer-sign -Wno-format -Wno-maybe-uninitialized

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


  # ---- OPPO A57 microSD/MMC stack (MSM8909Pkg, MSM8937 clock/GPIO) ----
  gA57MmcTokenSpaceGuid.PcdGpioTlmmBaseAddress|0x1000000
  gA57MmcTokenSpaceGuid.PcdGpioTlmmSummaryIrq|240
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIoOffset|0x1004
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIoElementSize|0x10
  gA57MmcTokenSpaceGuid.PcdGpioTlmmCtlOffset|0x1000
  gA57MmcTokenSpaceGuid.PcdGpioTlmmCtlElementSize|0x10
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrCfgOffset|0x1008
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrCfgElementSize|0x10
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrStatusOffset|0x100C
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrStatusElementSize|0x10
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrTargetOffset|0x1008
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrTargetElementSize|0x10
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrEnableBit|0
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrStatusBit|0
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrAckHigh|FALSE
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrTargetBit|5
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrTargetKpssValue|4
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrRawStatusBit|4
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrPolarityBit|1
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrDetectionBit|2
  gA57MmcTokenSpaceGuid.PcdGpioTlmmIntrDetectionWidth|2
  gA57MmcTokenSpaceGuid.PcdGpioTlmmInBit|0
  gA57MmcTokenSpaceGuid.PcdGpioTlmmOutBit|1
  gA57MmcTokenSpaceGuid.PcdGpioTlmmOeBit|9
  gA57MmcTokenSpaceGuid.PcdGpioTlmmMuxBit|2
  gA57MmcTokenSpaceGuid.PcdGpioTlmmDrvBit|6
  gA57MmcTokenSpaceGuid.PcdGpioTlmmPullBit|0
  gA57MmcTokenSpaceGuid.PcdGpioTlmmNumFunctions|12
  gA57MmcTokenSpaceGuid.PcdSdccMciHcMode|0x78
  gA57MmcTokenSpaceGuid.PcdSdccHcPwrctlStatusReg|0xDC
  gA57MmcTokenSpaceGuid.PcdSdccHcPwrctlMaskReg|0xE0
  gA57MmcTokenSpaceGuid.PcdSdccHcPwrctlClearReg|0xE4
  gA57MmcTokenSpaceGuid.PcdSdccHcPwrctlCtlReg|0xE8
  gA57MmcTokenSpaceGuid.PcdMmcSdhciDdrCfgVal|0x80040870
  gA57MmcTokenSpaceGuid.PcdMmcSdc1HdrvPullCtlOffset|0x2044
  gA57MmcTokenSpaceGuid.PcdMmcSdc2HdrvPullCtlOffset|0x2048
  gA57MmcTokenSpaceGuid.PcdGicSpiStart|32

[Components.common]
  # Volume-Up button -> SimpleTextIn (short press = Down, long press = Enter)
  Platform/OPPO/msm8937/ButtonsDxe/ButtonsDxe.inf

  # microSD (SDCC2) via Qualcomm LK MMCHS driver (BlockIo -> FAT)
  MSM8909Pkg/Drivers/SdhciMMCHSDxe/SdhciMMCHS.inf

  # Minimal ACPI tables (DSDT/FADT/MADT/GTDT) for Windows on ARM
  Platform/OPPO/msm8937/AcpiDxe/A57AcpiDxe.inf

  # Goodix GT1x touchscreen -> EFI_ABSOLUTE_POINTER_PROTOCOL
  Platform/OPPO/msm8937/GoodixTouchDxe/GoodixTouchDxe.inf
