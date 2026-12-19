// per-device BSP DXEs for OPPO A57 (a57)
//
// Minimal ACPI tables (FADT/MADT/GTDT built in code, DSDT compiled from ASL)
// are installed by A57AcpiDxe so that Windows can bring up the CPUs/GIC/timer.

// Volume Up/Down on TLMM GPIO 127/128 -> EFI_SIMPLE_TEXT_INPUT_PROTOCOL
// Short press moves the selection down, a >=800 ms hold acts as Enter.
INF Platform/OPPO/msm8937/ButtonsDxe/ButtonsDxe.inf

// ACPI tables for Windows on ARM
INF Platform/OPPO/msm8937/AcpiDxe/A57AcpiDxe.inf

// Goodix GT1x touchscreen -> AbsolutePointer for SimpleInit
INF Platform/OPPO/msm8937/GoodixTouchDxe/GoodixTouchDxe.inf

// microSD (SDCC2) via Qualcomm LK MMCHS driver (BlockIo -> FAT)
INF MSM8909Pkg/Drivers/SdhciMMCHSDxe/SdhciMMCHS.inf

//
// Auto-run storage probe at shell start, so the result is visible without
// any keyboard (we only have a two GPIO buttons so far).
//
FILE FREEFORM = 7b1e2c94-6a3d-4f58-9c27-8d5a41b3e6f2 {
  SECTION RAW = Platform/OPPO/msm8937/a57-startup.nsh
  SECTION UI  = "startup.nsh"
}
