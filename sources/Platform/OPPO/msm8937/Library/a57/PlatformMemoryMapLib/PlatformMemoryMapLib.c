/*
 * PlatformMemoryMapLib for OPPO A57 (16061), MSM8937/MSM8940, 3 GiB RAM.
 *
 * Layout derived from blueyfish/android_kernel_oppo_msm8937 lineage-22.1:
 *   arch/arm64/boot/dts/qcom/oppo-msm8937/msm8937.dtsi
 *   arch/arm64/boot/dts/qcom/oppo-msm8937/msm8940.dtsi
 *   arch/arm64/boot/dts/qcom/msm8937.dtsi
 *
 *   other_ext/TZ     0x84A00000 + 0x01E00000  (qseecom 0x84A00000+0x1900000)
 *   MODEM            0x86800000 + 0x05000000
 *   ADSP             0x8D200000 + 0x01200000  (A57 override, +1 MiB)
 *   WCNSS            0x8E400000 + 0x00700000  (A57 override)
 *   cont_splash FB   0x90000000 + 0x01400000  (720x1280 24bpp)
 *   RAMOPS           0xB0000000 + 0x00800000  (from msm8937.dtsi)
 *   GICv2            Dist 0x0B000000, CPU IF 0x0B002000
 *   WDT              0x0B017000
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 */

#include <Library/BaseLib.h>
#include <Library/PlatformMemoryMapLib.h>

static ARM_MEMORY_REGION_DESCRIPTOR_EX gDeviceMemoryDescriptorEx[] = {
  {"RAM Partition",    0x40000000, 0x44A00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"TZ / QSEECOM",     0x84A00000, 0x01E00000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, NS_DEVICE},
  {"RAM Partition",    0x86800000, 0x00400000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"MODEM FW",         0x86C00000, 0x04600000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, NS_DEVICE},
  {"ADSP FW",          0x8D200000, 0x01200000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, NS_DEVICE},
  {"WCNSS FW",         0x8E400000, 0x00700000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, NS_DEVICE},
  {"UEFI FD",          0x8EE00000, 0x00700000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  {"RAM Partition",    0x8F500000, 0x00B00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"Display Reserved", 0x90000000, 0x01400000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_THROUGH_XN},
  {"CPU Vectors",      0x91400000, 0x00001000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  {"MMU PageTables",   0x91401000, 0x00003000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},
  {"UEFI Stack",       0x91404000, 0x00040000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},
  {"SimpleInit DT",    0x9F200000, 0x00100000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},
  {"RAM Partition",    0x91444000, 0x0DBBC000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"RAM Partition",    0x9F300000, 0x00C00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"RAMOPS",           0xB0000000, 0x00800000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},
  {"DXE Heap",         0xA0000000, 0x10000000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"IMEM Base",        0x08600000, 0x00010000, NoHob,  MMAP_IO, INITIALIZED, Conv,   NS_DEVICE},
  {"SMEM",             0x08630000, 0x00100000, NoHob,  MMAP_IO, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN},
  {"TLMM",             0x01000000, 0x00300000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"GCC",              0x01800000, 0x00080000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MDSS",             0x01A00000, 0x000A0000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"GIC",              0x0B000000, 0x00400000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"WDT",              0x0B017000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"PS_HOLD",          0x004AB000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"SPMI",             0x0200F000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"BLSP1 UART2",      0x078B0000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"SDCC1",            0x07824000, 0x00002000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"SDCC2",            0x07864000, 0x00002000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"DWC3 USB",         0x078DB000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Terminator",       0,          0,          0,      0,       0,           0,      0}
};

ARM_MEMORY_REGION_DESCRIPTOR_EX *GetPlatformMemoryMap()
{
  return gDeviceMemoryDescriptorEx;
}