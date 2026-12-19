/*
 * PlatformMemoryMapLib for OPPO A57 (16061), MSM8937/MSM8940, 3 GiB RAM.
 *
 * Derived from blueyfish/android_kernel_oppo_msm8937 lineage-22.1:
 *   arch/arm64/boot/dts/qcom/oppo-msm8937/msm8937.dtsi
 *   arch/arm64/boot/dts/qcom/oppo-msm8937/msm8940.dtsi
 *   arch/arm64/boot/dts/qcom/msm8937.dtsi
 *
 *   other_ext/TZ   0x84A00000 + 0x01E00000
 *   MODEM          0x86800000 + 0x05000000   (ends 0x8B800000)
 *   (free)         0x8B800000 + 0x01A00000   (26 MiB, adsp moved to 0x8D200000)
 *   ADSP FW        0x8D200000 + 0x01200000   (msm8940 override)
 *   WCNSS FW       0x8E400000 + 0x00700000   (msm8940 override)
 *   (free)         0x8EB00000 + 0x00300000
 *   UEFI FD        0x8EE00000 + 0x00700000
 *   (free)         0x8F500000 + 0x00B00000
 *   cont_splash    0x90001000 + 0x01400000   (720x1280 24bpp)
 *   CPU vectors    0x91400000, MMU tables 0x91401000, stack 0x91404000
 *   SimpleInit DT  0x9F200000
 *   PSTORE/info    0x9FF00000 + 0x00100000   (Info Blk @ 0x9FFFF000)
 *   DXE heap       0xA0000000 + 0x10000000
 *   ramoops        0xB0000000 + 0x00800000
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 */

#include <Library/BaseLib.h>
#include <Library/PlatformMemoryMapLib.h>

static ARM_MEMORY_REGION_DESCRIPTOR_EX gDeviceMemoryDescriptorEx[] = {
  /*
   * [a57] Real 3 GiB DRAM is 0x20000000..0xDFFFFFFF, as reported by lk2nd's
   * own /memory node (two ranges 0x20000000+0x60000000 and
   * 0x80000000+0x60000000). Earlier code used 0x40000000..0xFFFFFFFF, which
   * left the lk2nd DTB at 0x23400000 unmapped and crashed KernelFdtDxe.
   */
  {"RAM Partition",    0x20000000, 0x03400000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"LK2ND DTB/ATAGS",  0x23400000, 0x00100000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},
  {"RAM Partition",    0x23500000, 0x00100000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"LK2ND INITRD",     0x23600000, 0x00001000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},
  {"RAM Partition",    0x23601000, 0x01C9F000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"RAM Partition",    0x40000000, 0x44A00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  /* ---- TZ / qseecom carve-out ---- */
  {"TZ / QSEECOM",     0x84A00000, 0x01E00000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, NS_DEVICE},

  /* ---- remote processor firmware (stock DTB modem_region is 0x6A00000) ---- */
  {"MODEM FW",         0x86800000, 0x06A00000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, NS_DEVICE},

  {"ADSP FW",          0x8D200000, 0x01200000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, NS_DEVICE},
  {"WCNSS FW",         0x8E400000, 0x00700000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, NS_DEVICE},

  {"RAM Partition",    0x8EB00000, 0x00300000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  /* ---- UEFI firmware volume ---- */
  {"UEFI FD",          0x8EE00000, 0x00700000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},

  {"RAM Partition",    0x8F500000, 0x00B00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  /* ---- display (cont_splash_mem, stock splash_region 0x90000000+0x1400000) ---- */
  {"Display Reserved", 0x90000000, 0x01400000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_THROUGH_XN},

  /* ---- boot services scratch ---- */
  {"CPU Vectors",      0x91400000, 0x00001000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  {"MMU PageTables",   0x91401000, 0x00003000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},
  {"UEFI Stack",       0x91404000, 0x00040000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},

  {"RAM Partition",    0x91444000, 0x0DBBC000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  {"RAM Partition",    0x9F000000, 0x00200000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
  {"SimpleInit DT",    0x9F200000, 0x00100000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},
  {"RAM Partition",    0x9F300000, 0x00C00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  /* ---- pstore / info block (0x9FFFF000) ---- */
  {"PSTORE",           0x9FF00000, 0x00100000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},

  /* ---- DXE heap ---- */
  {"DXE Heap",         0xA0000000, 0x10000000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  /* ---- ramoops ---- */
  {"RAMOPS",           0xB0000000, 0x00800000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},

  /* ---- remaining RAM up to the top of real 3 GiB DRAM ---- */
  {"RAM Partition",    0xB0800000, 0x0F780000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  /* ---- A57 stage log (lk2nd ramoops region, survives reset) ---- */
  {"A57 LOG (lk2nd ramoops)", 0xBFF80000, 0x00080000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},
  {"RAM Partition",    0xC0000000, 0x20000000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},

  /* ---- MMIO ---- */
  {"IMEM Base",        0x08600000, 0x00010000, NoHob,  MMAP_IO, INITIALIZED, Conv,   NS_DEVICE},
  {"SMEM",             0x08630000, 0x00100000, NoHob,  MMAP_IO, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN},
  {"TLMM",             0x01000000, 0x00300000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"GCC",              0x01800000, 0x00080000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MDSS",             0x01A00000, 0x000A0000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"GIC",              0x0B000000, 0x00400000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"WDT",              0x0B017000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"PS_HOLD",          0x004AB000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"SPMI",             0x0200F000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"SPMI CHNLS",       0x02400000, 0x00080000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"SPMI OBS",         0x02C00000, 0x01000000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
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