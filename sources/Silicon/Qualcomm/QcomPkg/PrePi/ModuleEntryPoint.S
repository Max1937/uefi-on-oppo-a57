#include <Library/PcdLib.h>
#include <AsmMacroIoLibV8.h>
#include <Chipset/AArch64.h>

.text
.align 3

.set CTRL_SPAN_BIT, (1 << 23)

/*
 * A57 early SEC stage log at 0xBFF80000 (lk2nd ramoops).
 * +0 magic "A57LOG01", +8 last stage. Safe to write before MMU/cache setup.
 */
.macro A57_EARLY_LOG value
	movz	x9, #0xBFF8, lsl #16
	movz	x13, #0x3541
	movk	x13, #0x4C37, lsl #16
	movk	x13, #0x474F, lsl #32
	movk	x13, #0x3130, lsl #48
	str	x13, [x9]
	movz	x14, #\value
	str	x14, [x9, #8]
	dc	civac, x9
.endm

GCC_ASM_IMPORT (CEntryPoint)
GCC_ASM_IMPORT (SecondaryCEntryPoint)

GCC_ASM_IMPORT (ArmEnableInstructionCache)
GCC_ASM_IMPORT (ArmEnableDataCache)
GCC_ASM_IMPORT (ArmInvalidateTlb)

GCC_ASM_EXPORT (_ModuleEntryPoint)
GCC_ASM_EXPORT (SecondaryCpuEntry)

.global _StackBase
.global _StackSize

_StackBase:
  .quad FixedPcdGet32(PcdPrePiStackBase)

_StackSize:
  .quad FixedPcdGet32(PcdPrePiStackSize)

_ModuleEntryPoint:
  A57_EARLY_LOG 20
  mov x10, FixedPcdGet64 (PcdDeviceTreeStore)
  /*
   * [a57] lk2nd boots AArch64 images through scm_elexec_call(kernel, tags):
   * param.el1_x0 = dtb_offset and the secure monitor enters the image with
   * x0 = DTB pointer (see platform/msm_shared/scm.c). The earlier code saved
   * x2, which has no defined handoff value, so PcdDeviceTreeStore contained
   * garbage (all-F) and KernelFdtDxe faulted. Save x0 as upstream does.
   */
  str x0, [x10] // x0 = DTB pointer on AArch64 handoff

  mov x0, #0
  mov x1, #0

  A57_EARLY_LOG 21
  /* First ensure all interrupts are disabled */
  bl ASM_PFX(ArmDisableInterrupts)

  A57_EARLY_LOG 22
  /* Ensure that the MMU and caches are off */
  bl ASM_PFX(ArmDisableCachesAndMmu)

  /* Invalide I-Cache */
  bl ASM_PFX(ArmInvalidateInstructionCache)

  /* Invalidate TLB */
  bl ASM_PFX(ArmInvalidateTlb)

  mrs x0, sctlr_el1
  orr x0, x0, #CTRL_SPAN_BIT
  msr sctlr_el1, x0

  A57_EARLY_LOG 23
_SetupExceptionVector:
  ldr x0, =FixedPcdGet64(PcdCpuVectorBaseAddress)
  bl ArmWriteVBar

  A57_EARLY_LOG 24
  mrs     x4, mpidr_el1
  and     x4, x4, #0xFFFF
  lsr     x4, x4, #8
  /*
   * [a57] MSM8937/MSM8940 is dual-cluster; lk2nd hands off on the boot CPU
   * which may be cluster 1 (affinity1=1). The stock check treats any
   * non-zero affinity1 as secondary and jumps to SecondaryCpuEntry, which
   * immediately ASSERT(FALSE)s. At handoff only the boot CPU is running,
   * so force the primary path unconditionally.
   */
  // cbnz    x4, SecondaryCpuEntry
  nop
  A57_EARLY_LOG 30

  ldr x1, dead
  add x2, x0, #0x800
  mov x3, x0

_FillVectors:
  stp     x1, x1, [x3], #16 /* Fill every 16 byte */
  cmp     x3, x2
  b.lt    _FillVectors

  A57_EARLY_LOG 31
_DonNotTrap_VFP_SIMD:
  mrs x0, CPACR_EL1
  /* Bit 20 and 21 */
  orr x0, x0, #0x300000
  msr CPACR_EL1, x0
  isb sy

  A57_EARLY_LOG 26
_SetupPrimaryCoreStack:
  ldr x0, _StackBase     /* Stack base arg0 */
  ldr x1, _StackSize     /* Stack size arg1 */

  /* Zero Init stack */
  add x2, x0, x1         /* End of Stack */
  mov x3, x0             /* Stack Base */

  mov v4.d[0], xzr
  mov v4.d[1], xzr
  mov v5.16b, v4.16b
  mov v6.16b, v4.16b
  mov v7.16b, v4.16b

_ClearStack:
  /* Assumes StackBase is 128-bit aligned, StackSize is a multiple of 64B */
  st4   {v4.16b, v5.16b, v6.16b, v7.16b}, [x3], #64  /* Fill every 64 bytes */
  cmp   x3, x2                                   /* Compare Size */
  b.lt  _ClearStack

  add sp, x2, xzr                                /* Initalize SP */

  A57_EARLY_LOG 27
_EnableCache:
  bl ArmInvalidateDataCache
  bl ASM_PFX(ArmEnableInstructionCache)
  bl ASM_PFX(ArmEnableDataCache)

  A57_EARLY_LOG 28
_PrepareArguments:
  /* x0 = _StackBase and x1 = _StackSize */
  ldr x0, _StackBase     /* Stack base arg0 */
  ldr x1, _StackSize     /* Stack size arg1 */

  A57_EARLY_LOG 29
  bl CEntryPoint

.align 3
dead:
  b dead                      /* We should never get here */

SecondaryCpuEntry:
  A57_EARLY_LOG 32
  /* Keep the incoming index */
  mov x19, x4

  mov x5, #0x8
  sub x4, x5, x4

  ubfiz x2, x4, #15, #8

_SetupSecondaryCoreStack:
  ldr x3, _StackBase     /* Stack base arg0 */

  add x2, x3, x2
  sub x3, x2, #0x8000    /* Stack size arg1 */

  mov x4, xzr
  mov x5, xzr

_ClearStackSecondary:
  /* Assumes StackBase is 128-bit aligned, StackSize is a multiple of 16B */
  stp     x4, x5, [x3], #16
  cmp     x3, x2                                   /* Compare Size */
  b.lt    _ClearStackSecondary

  add sp, x2, xzr                                  /* Initalize SP */

  bl ArmInvalidateDataCache

  /* Enter MpPark spin */
  mov x0, x19
  bl SecondaryCEntryPoint

secondarydead:
  wfe
  b secondarydead                      /* We should never get here */