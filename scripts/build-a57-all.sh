#!/bin/bash
# Canonical build script for OPPO A57 (16061), MSM8937/MSM8940.
# The sources/ tree is laid out exactly like the edk2-msm workspace root,
# so we copy it wholesale, then apply our modified SEC/DXE files on top.
set -e
cd $HOME/edk2-msm || exit 1
export PATH=$PATH:/usr/sbin
export USE_IASL=true

SRC="$HOME/uefi-on-oppo-a57/sources"

# [a57] never let a failed build leave a stale image for upload
rm -f boot-a57.img uefi-a57* workspace/uefi-a57*

# [a57] incremental helper: only touch files whose content actually changed,
# so cached edk2-msm object files are reused instead of rebuilt every run.
sync_src() {
  if command -v rsync >/dev/null 2>&1; then
    rsync -a --checksum --exclude='.git' "$SRC"/ "$HOME/edk2-msm"/
  else
    ( cd "$SRC" && find . -type f -print0 ) | while IFS= read -r -d '' f; do
      src="$SRC/$f"; dst="$HOME/edk2-msm/$f"
      if [ ! -f "$dst" ] || ! cmp -s "$src" "$dst"; then
        mkdir -p "$(dirname "$dst")"; cp "$src" "$dst"
      fi
    done
  fi
}
copy_if_changed() {
  local s="$1" d="$2"
  if [ -f "$d" ] && cmp -s "$s" "$d"; then return 0; fi
  cp "$s" "$d"
}

echo "===== 1. install ALL sources (incremental content sync) ====="
sync_src

echo "--- overlay modified SEC/DXE files onto QcomPkg ---"
# Our Pi.c / SimpleFbDxe.c live under Silicon/Qualcomm/msm8937 in sources/;
# the DSC still builds the QcomPkg copies, so overwrite them here.
copy_if_changed "$SRC/Silicon/Qualcomm/msm8937/Pi.c" Silicon/Qualcomm/QcomPkg/PrePi/Pi.c
copy_if_changed "$SRC/Silicon/Qualcomm/msm8937/SimpleFbDxe.c" Silicon/Qualcomm/QcomPkg/Drivers/SimpleFbDxe/SimpleFbDxe.c
copy_if_changed "$SRC/tools/BootShim/BootShim-a57.S" tools/BootShim/BootShim.S
# [a57] mirror SerialPortLib DEBUG output into ramoops so DXE crash logs survive
copy_if_changed "$SRC/Silicon/Qualcomm/QcomPkg/Library/FrameBufferSerialPortLib/FrameBufferSerialPortLib.c" Silicon/Qualcomm/QcomPkg/Library/FrameBufferSerialPortLib/FrameBufferSerialPortLib.c
# [a57] auto-reset instead of hanging on unhandled exception (APCS watchdog)
copy_if_changed "$SRC/Silicon/Qualcomm/QcomPkg/Library/DefaultExceptionHandlerLib/AArch64/DefaultExceptionHandler.c" Common/edk2/ArmPkg/Library/DefaultExceptionHandlerLib/AArch64/DefaultExceptionHandler.c

echo "--- fingerprints (verify what got installed) ---"
md5sum Platform/OPPO/msm8937/a57.dsc \
       Platform/OPPO/msm8937/SdhcPlatformDxe/SdhcPlatformDxe.c \
       Platform/OPPO/msm8937/FdtBlob_compat/a57.dtb \
       Silicon/Qualcomm/msm8937/Library/PlatformPeiLib/PlatformPeiLib.inf

echo "===== 1b. compile DSDT.asl -> DsdtAml.c ====="
if ! command -v iasl >/dev/null 2>&1; then
  echo "ERROR: iasl (acpica-tools) is required to compile DSDT.asl"
  exit 1
fi
ASLDIR=Platform/OPPO/msm8937/AcpiDxe
( cd "$ASLDIR" && iasl DSDT.asl ) > "$HOME/iasl-a57.log" 2>&1 || {
  cat "$HOME/iasl-a57.log"; exit 1;
}
cat "$HOME/iasl-a57.log"
if [ ! -f "$ASLDIR/DSDT.aml" ]; then
  echo "ERROR: iasl did not produce $ASLDIR/DSDT.aml"
  find . -name 'DSDT.aml'
  exit 1
fi
python3 - <<'PYEOF'
import os
aml = open('Platform/OPPO/msm8937/AcpiDxe/DSDT.aml', 'rb').read()
out = 'Platform/OPPO/msm8937/AcpiDxe/DsdtAml.c'
lines = []
lines.append('/* Auto-generated from DSDT.asl by iasl. Do not edit. */')
lines.append('#include <Uefi.h>')
lines.append('UINT8 gA57DsdtAml[] = {')
for i in range(0, len(aml), 12):
    lines.append('  ' + ', '.join('0x%02X' % b for b in aml[i:i+12]) + ',')
lines.append('};')
lines.append('UINT32 gA57DsdtAmlSize = sizeof (gA57DsdtAml);')
text = '\n'.join(lines) + '\n'
if not os.path.exists(out) or open(out).read() != text:
    open(out, 'w').write(text)
print('DsdtAml.c generated from %d AML bytes' % len(aml))
PYEOF

echo "===== 2. patch SdMmcPciHcDxe MediaPresent (GPIO card detect) ====="
python3 - <<'PYEOF'
p = 'Common/edk2/MdeModulePkg/Bus/Pci/SdMmcPciHcDxe/SdMmcPciHci.c'
s = open(p).read()
old = """  if ((PresentState & BIT16) != 0) {
    *MediaPresent = TRUE;
  } else {
    *MediaPresent = FALSE;
  }"""
new = """  // [a57] card detect is GPIO67, not SDHCI PresentState.BIT16.
  *MediaPresent = TRUE;
  (VOID)PresentState;"""
if new in s:
    print('already patched')
elif old in s:
    open(p, 'w').write(s.replace(old, new))
    print('patched')
else:
    print('PATTERN NOT FOUND - check the source')
PYEOF

echo "===== 2b. enable full DEBUG output in RELEASE (ramoops mirror) ====="
python3 - <<'PYEOF'
p = 'Silicon/Qualcomm/QcomPkg/QcomCommonDsc.inc'
s = open(p).read()
old = "  gEfiMdePkgTokenSpaceGuid.PcdDebugPrintErrorLevel|0x80000000"
new = "  gEfiMdePkgTokenSpaceGuid.PcdDebugPrintErrorLevel|0xE0000007"
if old in s:
    open(p, 'w').write(s.replace(old, new))
    print('enabled full DEBUG print level in RELEASE')
elif new in s:
    print('DEBUG print level already enabled')
else:
    print('PATTERN NOT FOUND - check QcomCommonDsc.inc')
PYEOF

echo "===== 2c. fetch and patch MSM8909Pkg (MSM8937 MMC stack) ====="
SDM450_TAR="$HOME/sdm450-msm8909.tar.gz"
SDM450_DIR="$HOME/edk2-sdm450-master"
rm -rf "$SDM450_DIR"
curl -fsSL --retry 3 "https://github.com/WinExperements/edk2-sdm450/archive/refs/heads/master.tar.gz" -o "$SDM450_TAR"
tar -xzf "$SDM450_TAR" -C "$HOME"
rm -rf "$HOME/edk2-msm/MSM8909Pkg"
cp -a "$SDM450_DIR/MSM8909Pkg" "$HOME/edk2-msm/MSM8909Pkg"
python3 - <<'PYEOF'
import os, shutil, re, sys
pkg = 'MSM8909Pkg'

def rep(path, old, new):
    with open(path) as f:
        s = f.read()
    if old not in s:
        print('MISSING in %s: %r' % (path, old[:80]))
        sys.exit(1)
    with open(path, 'w') as f:
        f.write(s.replace(old, new))

# 1. MSM8937 platform headers
for f in ['clock.h', 'gpio.h', 'iomap.h', 'irqs.h']:
    src = f'{pkg}/Include/Platform/msm8952/{f}'
    dst = f'{pkg}/Include/Platform/{f}'
    if not os.path.exists(src):
        print('MISSING platform header', src)
        sys.exit(1)
    shutil.copyfile(src, dst)

# 2. use the MSM8937 clock table
rep(f'{pkg}/Library/QcomPlatformClockInitLib/QcomPlatformClockInitLib.inf',
    'msm8953-clock.c', 'msm8952-clock.c')

# 3. rename the MSM8909Pkg token space (base QcomPkg uses a different gQcomTokenSpaceGuid)
p = f'{pkg}/MSM8909Pkg.dec'
with open(p) as f:
    s = f.read()
if 'gQcomTokenSpaceGuid = {' not in s:
    print('MISSING gQcomTokenSpaceGuid line')
    sys.exit(1)
s = s.replace('gQcomTokenSpaceGuid = {', 'gA57MmcTokenSpaceGuid = {')
s = s.replace('gQcomTokenSpaceGuid.', 'gA57MmcTokenSpaceGuid.')
if 'gQcomTokenSpaceGuid' in s:
    print('ERROR: gQcomTokenSpaceGuid still present')
    sys.exit(1)
with open(p, 'w') as f:
    f.write(s)

# 4. rename PCD references in the INFs we build
for p in [f'{pkg}/Drivers/SdhciMMCHSDxe/SdhciMMCHS.inf',
          f'{pkg}/Library/TargetMmcSdhciLib/QcomTargetMmcSdhciLib.inf',
          f'{pkg}/Drivers/GpioTlmmDxe/GpioTlmmImplLib.inf']:
    with open(p) as f:
        s = f.read()
    if 'gQcomTokenSpaceGuid.' not in s:
        print('MISSING gQcomTokenSpaceGuid in', p)
        sys.exit(1)
    with open(p, 'w') as f:
        f.write(s.replace('gQcomTokenSpaceGuid.', 'gA57MmcTokenSpaceGuid.'))

# 5. SdhciMMCHS.inf: AArch64 build flags, GIC protocol and Depex
p = f'{pkg}/Drivers/SdhciMMCHSDxe/SdhciMMCHS.inf'
with open(p) as f:
    s = f.read()
s = s.replace('[BuildOptions.ARM]\n  GCC:*_*_*_CC_FLAGS = -Wno-pointer-to-int-cast\n',
              '[BuildOptions.ARM]\n  GCC:*_*_*_CC_FLAGS = -Wno-pointer-to-int-cast\n\n'
              '[BuildOptions.AARCH64]\n  GCC:*_*_*_CC_FLAGS = -Wno-pointer-to-int-cast -Wno-int-conversion\n')
if '[BuildOptions.AARCH64]' not in s:
    print('failed to add AARCH64 build options')
    sys.exit(1)
if 'gHardwareInterruptProtocolGuid' not in s:
    s = s.replace('  gEfiDevicePathProtocolGuid\n',
                  '  gEfiDevicePathProtocolGuid\n  gHardwareInterruptProtocolGuid\n')
if 'gHardwareInterruptProtocolGuid' not in s:
    print('failed to add HardwareInterrupt protocol')
    sys.exit(1)
s = s.replace('[Depex]\n  TRUE', '[Depex]\n  gHardwareInterruptProtocolGuid')
if 'gHardwareInterruptProtocolGuid' not in s.split('[Depex]')[-1]:
    print('failed to change Depex')
    sys.exit(1)
with open(p, 'w') as f:
    f.write(s)

# 5b. MMCHS driver: explicitly init clock/gpio globals (RELEASE skips ctors)
#     and add fixed-address diagnostics at 0xBFFD0130..0x13C
p = f'{pkg}/Drivers/SdhciMMCHSDxe/MMCHS.c'
with open(p) as f:
    s = f.read()
old = "  // let the target register MMC devices\n  LibQcomTargetMmcSdhciInit (PlatformCallbackInitSlot);\n\n  return EFI_SUCCESS;"
new = "  // [a57] RELEASE skips library constructors; gClock/gGpioTlmm are NULL.\n  MmioWrite32 (0xBFFD0130, (UINT32)(UINTN)gClock);\n  ClockImplLibInitialize ();\n  MmioWrite32 (0xBFFD0134, (UINT32)(UINTN)gClock);\n  GpioTlmmImplLibInitialize ();\n  MmioWrite32 (0xBFFD0138, 0x4D4D4300);\n  LibQcomTargetMmcSdhciInit (PlatformCallbackInitSlot);\n  MmioWrite32 (0xBFFD0138, 0x4D4D4307);\n  return EFI_SUCCESS;"
if s.count(old) != 1:
    print('MISSING MMCHSInitialize block')
    sys.exit(1)
s = s.replace(old, new)
old = "  // initialize MMC device\n  struct mmc_device *dev = mmc_init (config);\n  if (dev == NULL) {\n    return NULL;\n  }"
new = "  // initialize MMC device\n  MmioWrite32 (0xBFFD013C, 0x4D4D4305);\n  struct mmc_device *dev = mmc_init (config);\n  MmioWrite32 (0xBFFD013C, 0x4D4D4306);\n  if (dev == NULL) {\n    MmioWrite32 (0xBFFD013C, 0x4D4D43E5);\n    return NULL;\n  }"
if s.count(old) != 1:
    print('MISSING mmc_init block')
    sys.exit(1)
s = s.replace(old, new)
with open(p, 'w') as f:
    f.write(s)

p = f'{pkg}/Drivers/SdhciMMCHSDxe/MMCHS.h'
with open(p) as f:
    s = f.read()
anchor = '#include <Library/QcomPlatformMmcLib.h>\n'
if anchor not in s:
    print('MISSING MMCHS.h include anchor')
    sys.exit(1)
s = s.replace(anchor, '#include <Library/QcomClockLib.h>\n#include <Library/QcomGpioTlmmLib.h>\n' + anchor)
with open(p, 'w') as f:
    f.write(s)

# 5c. sdhci.c: use the msm8916 version which fixes ADMA descriptor tables
#     to use AllocateAlignedPages/FreePages (proper cache-line alignment for
#     non-coherent MSM SDCC), then bound the clock-stability wait.
import re as _re, urllib.request as _urllib
_url = 'https://raw.githubusercontent.com/Daniel224455/edk2-msm8916/main/Msm8916Pkg/Drivers/SdhciMMCHSDxe/sdhci.c'
_sdhci = _urllib.urlopen(_url, timeout=60).read().decode('utf-8')
open(f'{pkg}/Drivers/SdhciMMCHSDxe/sdhci.c', 'w').write(_sdhci)
p = f'{pkg}/Drivers/SdhciMMCHSDxe/sdhci.c'
with open(p) as f:
    s = f.read()
# bound the clock-stability wait (was unbounded -> hangs if clock never stable)
pat = re.compile(r'([ \t]*)while \(!\(REG_READ16\(host, SDHCI_CLK_CTRL_REG\) & SDHCI_CLK_STABLE\)\)\s*\n\1\s*;\s*\n')
repl = ('\\1// [a57] bounded clock-stable wait\\n'
        '\\1{\\n'
        '\\1  UINT32 a57_to = 100000;\\n'
        '\\1  MmioWrite32 (0xBFFD0140, 0x4D4D4401);\\n'
        '\\1  while (!(REG_READ16(host, SDHCI_CLK_CTRL_REG) & SDHCI_CLK_STABLE)) {\\n'
        '\\1    if (--a57_to == 0) {\\n'
        '\\1      MmioWrite32 (0xBFFD0140, 0x4D4D44E1);\\n'
        '\\1      return 1;\\n'
        '\\1    }\\n'
        '\\1    gBS->Stall (1);\\n'
        '\\1  }\\n'
        '\\1  MmioWrite32 (0xBFFD0140, 0x4D4D4402);\\n'
        '\\1}\\n')
s, n = pat.subn(repl, s, count=1)
if n != 1:
    print('MISSING clock-stable loop in msm8916 sdhci.c')
    sys.exit(1)
with open(p, 'w') as f:
    f.write(s)
print('msm8916 sdhci.c installed + clock wait bounded')

# 5d. sdhci_msm.c: trace sdhci_msm_init stages to find the exact hang point
p = f'{pkg}/Drivers/SdhciMMCHSDxe/sdhci_msm.c'
with open(p) as f:
    s = f.read()
repls = [
    ('\tsdhci_reset(host, SDHCI_SOFT_RESET);',
     '\tMmioWrite32 (0xBFFD0148, 0x4D4D4420);\n\tsdhci_reset(host, SDHCI_SOFT_RESET);\n\tMmioWrite32 (0xBFFD0148, 0x4D4D4421);'),
    ('\tsdhci_clear_power_ctrl_irq(config);',
     '\tMmioWrite32 (0xBFFD0148, 0x4D4D4422);\n\tsdhci_clear_power_ctrl_irq(config);\n\tMmioWrite32 (0xBFFD0148, 0x4D4D4423);'),
    ('\tregister_int_handler(config->pwr_irq, (int_handler)sdhci_int_handler, (void *)config);',
     '\tMmioWrite32 (0xBFFD0148, 0x4D4D4424);\n\tregister_int_handler(config->pwr_irq, (int_handler)sdhci_int_handler, (void *)config);\n\tMmioWrite32 (0xBFFD0148, 0x4D4D4425);'),
    ('\tunmask_interrupt(config->pwr_irq);',
     '\tMmioWrite32 (0xBFFD0148, 0x4D4D4426);\n\tunmask_interrupt(config->pwr_irq);\n\tMmioWrite32 (0xBFFD0148, 0x4D4D4427);'),
]
for old, new in repls:
    if s.count(old) != 1:
        print('MISSING sdhci_msm_init trace anchor:', old[:55])
        sys.exit(1)
    s = s.replace(old, new)
with open(p, 'w') as f:
    f.write(s)

# 6. target MMC library: SD slot 2, direct-MMIO GPIO96 power, 50 MHz, no HS200
p = f'{pkg}/Library/TargetMmcSdhciLib/QcomTargetMmcSdhciLib.c'
with open(p) as f:
    s = f.read()

# 6a. Keep the local TLMM helpers but rename them so they do not clash with
#     GpioTlmmImplLib's global tlmm_set_pull_ctrl symbol.  gGpioTlmm is NULL in
#     our RELEASE build, so route all pin config through these local helpers.
s = s.replace('tlmm_set_pull_ctrl', 'a57_tlmm_set_pull_ctrl')
s = s.replace('static void tlmm_set_pins(struct tlmm_cfgs *cfg)',
              'static void a57_tlmm_set_pins(struct tlmm_cfgs *cfg)')
s = s.replace('tlmm_set_pins(&pull_cfgs[i])', 'a57_tlmm_set_pins(&pull_cfgs[i])')
s = s.replace('gGpioTlmm->a57_tlmm_set_pull_ctrl', 'a57_tlmm_set_pull_ctrl')
s = s.replace('gGpioTlmm->tlmm_set_hdrive_ctrl', 'a57_tlmm_set_pull_ctrl')
if 'gGpioTlmm' in s:
    print('ERROR: gGpioTlmm still referenced')
    sys.exit(1)
if 'a57_a57_' in s:
    print('ERROR: double prefix in TLMM helper rename')
    sys.exit(1)

# 6b. SDC1 offsets -> SDC2 offsets
for a, b in [('SDC1_CLK_HDRV_CTL_OFF', 'SDC2_CLK_HDRV_CTL_OFF'),
             ('SDC1_CMD_HDRV_CTL_OFF', 'SDC2_CMD_HDRV_CTL_OFF'),
             ('SDC1_DATA_HDRV_CTL_OFF', 'SDC2_DATA_HDRV_CTL_OFF'),
             ('SDC1_CLK_PULL_CTL_OFF', 'SDC2_CLK_PULL_CTL_OFF'),
             ('SDC1_CMD_PULL_CTL_OFF', 'SDC2_CMD_PULL_CTL_OFF'),
             ('SDC1_DATA_PULL_CTL_OFF', 'SDC2_DATA_PULL_CTL_OFF')]:
    s = s.replace(a, b)

# 6c. GPIO96 power via direct MMIO + fixed-address diagnostics at 0xBFFD0100.
s, n = re.subn(r'^[ \t]*set_sdc_power_ctrl\(2\);[ \t]*$',
    '\twritel (0x4D4D4301, 0xBFFD0100);\n'
    '\twritel (0, 0xBFFD0104);\n'
    '\twritel (0, 0xBFFD0108);\n'
    '\twritel (0, 0xBFFD010C);\n'
    '\twritel (0, 0xBFFD0110);\n'
    '\t// [a57] GPIO96 = microSD VDD enable: output high, direct MMIO\n'
    '\twritel (0x200, 0x01060000);\n'
    '\twritel (0x2, 0x01060004);\n'
    '\tgBS->Stall (20000);\n'
    '\twritel (0x4D4D4302, 0xBFFD0100);\n'
    '\twritel (readl (0x01060000), 0xBFFD0108);\n'
    '\twritel (readl (0x01060004), 0xBFFD010C);\n'
    '\tset_sdc_power_ctrl(2);\n'
    '\twritel (0x4D4D4303, 0xBFFD0100);\n'
    '\twritel (readl (SDC2_HDRV_PULL_CTL), 0xBFFD0110);\n',
    s, count=1, flags=re.M)
if n != 1:
    print('MISSING set_sdc_power_ctrl(2) for GPIO96 patch')
    sys.exit(1)

# 6d. 50 MHz, no HS200 + remaining diagnostics
if 'config.max_clk_rate  = MMC_CLK_177MHZ;' not in s:
    print('MISSING max_clk_rate')
    sys.exit(1)
s = s.replace('config.max_clk_rate  = MMC_CLK_177MHZ;', 'config.max_clk_rate  = 50000000;')
if 'config.hs200_support = 1;' not in s:
    print('MISSING hs200_support')
    sys.exit(1)
s = s.replace('config.hs200_support = 1;', 'config.hs200_support = 0;')
if 'config.hs400_support = 0;\n' not in s:
    print('MISSING hs400_support')
    sys.exit(1)
s = s.replace('config.hs400_support = 0;\n',
              'config.hs400_support = 0;\n'
              '\twritel ((UINT32)config.max_clk_rate, 0xBFFD0114);\n'
              '\twritel ((UINT32)config.hs200_support, 0xBFFD0118);\n'
              '\twritel ((UINT32)config.slot, 0xBFFD011C);\n'
              '\twritel ((UINT32)config.sdhc_base, 0xBFFD0120);\n'
              '\twritel ((UINT32)config.pwr_irq, 0xBFFD0124);\n')

# 6e. remove ASSERT so an absent card does not hang
s, n = re.subn(r'^[ \t]*ASSERT_EFI_ERROR\("Hanging here.*\n',
               '\t\t// [a57] do not assert if the card is absent\n',
               s, flags=re.M)
if n != 1:
    print('failed to remove ASSERT')
    sys.exit(1)

# 6f. InitSlot result + card geometry diagnostics
s, n = re.subn(r'if \(InitSlot\(&config\) == NULL\) \{.*?\n[ \t]*\}\n',
               '\tstruct mmc_device *dev = InitSlot (&config);\n'
               '\twritel (0x4D4D4304, 0xBFFD0100);\n'
               '\twritel (dev != NULL ? 1 : 0, 0xBFFD0104);\n'
               '\tif (dev != NULL) {\n'
               '\t\twritel ((UINT32)dev->card.block_size, 0xBFFD0128);\n'
               '\t\twritel ((UINT32)dev->card.capacity, 0xBFFD012C);\n'
               '\t} else {\n'
               '\t\twritel (0x4D4D43E4, 0xBFFD0100);\n'
               '\t}\n',
               s, count=1, flags=re.S)
if n != 1:
    print('failed to replace InitSlot block with diagnostics')
    sys.exit(1)

with open(p, 'w') as f:
    f.write(s)

# 6f2. mmc_sdhci.c: force single-block CMD17 reads to avoid Auto CMD12
#      timeout (multiblock CMD18 fails on this SDHCI).  Loop CMD17 per block.
p = f'{pkg}/Drivers/SdhciMMCHSDxe/mmc_sdhci.c'
with open(p) as f:
    s = f.read()
old = '''	if (num_blocks == 1)
		cmd.cmd_index = CMD17_READ_SINGLE_BLOCK;
	else
		cmd.cmd_index = CMD18_READ_MULTIPLE_BLOCK;'''
new = '''	// [a57] always use single-block CMD17 (CMD18+Auto CMD12 times out here)
	cmd.cmd_index = CMD17_READ_SINGLE_BLOCK;'''
if old not in s:
    print('MISSING CMD17/18 selection block')
    sys.exit(1)
s = s.replace(old, new)
# Force cmd23_support off so no multiblock hints
s = s.replace('cmd.cmd23_support = dev->card.scr.cmd23_support;', 'cmd.cmd23_support = 0;')
s = s.replace('cmd.cmd23_support = 0x1;', 'cmd.cmd23_support = 0;')

# Also force num_blocks=1 at send time so the controller programs a single
# block transfer (CMD17), matching the single-block command index.
old = '\tcmd.data.num_blocks = num_blocks;'
new = '\tcmd.data.num_blocks = 1;  // [a57] single-block only'
if old not in s:
    print('MISSING num_blocks assignment')
    sys.exit(1)
s = s.replace(old, new)
with open(p, 'w') as f:
    f.write(s)

# MMCHS.c: rewrite mmc_read to loop one 512-byte block at a time (CMD17),
# so multi-block reads become a series of reliable single-block reads.
p = f'{pkg}/Drivers/SdhciMMCHSDxe/MMCHS.c'
with open(p) as f:
    s = f.read()
import re as _re
pat = _re.compile(r'  while \(data_len > read_size\) \{.*?if \(data_len\)\s*ret = mmc_sdhci_read\([^\n]*\n', _re.S)
repl = ('  // [a57] read one block at a time (CMD17) to avoid Auto CMD12 timeouts\n'
        '  while (data_len >= block_size) {\n'
        '    ret = mmc_sdhci_read(Instance->MmcDev, (VOID *)sptr, (data_addr / block_size), 1);\n'
        '    if (ret) {\n'
        '      return ret;\n'
        '    }\n'
        '    sptr += block_size;\n'
        '    data_addr += block_size;\n'
        '    data_len -= block_size;\n'
        '  }\n')
s, n = pat.subn(repl, s, count=1)
if n != 1:
    print('MISSING mmc_read loop block (regex)')
    sys.exit(1)
with open(p, 'w') as f:
    f.write(s)

# 6f3. MMCHS.c: manual cache maintenance - replace mmc_read with a version
#      that does cache-line-aligned invalidate before and after each CMD17 read.
import base64 as _b64
p = f'{pkg}/Drivers/SdhciMMCHSDxe/MMCHS.c'
with open(p) as f:
    s = f.read()
_new_mmc_read = _b64.b64decode(
    'U1RBVElDIFVJTlQzMiBtbWNfcmVhZChCSU9fSU5TVEFOQ0UgKkluc3RhbmNlLCBVSU5UNjQgZGF0YV9hZGRyLCBVSU5UMzIgKm91dCwgVUlOVDMyIGRhdGFfbGVuKQp7CiAgVUlOVDMyIHJldCA9IDA7CiAgVUlOVDMyIGJsb2NrX3NpemU7CiAgVUlOVDggKnNwdHIgPSAoVUlOVDggKilvdXQ7CgogIGJsb2NrX3NpemUgPSBJbnN0YW5jZS0+QmxvY2tNZWRpYS5CbG9ja1NpemU7CgogIEFTU0VSVCghKGRhdGFfYWRkciAlIGJsb2NrX3NpemUpKTsKICBBU1NFUlQoIShkYXRhX2xlbiAlIGJsb2NrX3NpemUpKTsKCiAgLy8gW2E1N10gbWFudWFsIGNhY2hlIG1haW50ZW5hbmNlOiBpbnZhbGlkYXRlIHRoZSBkZXN0aW5hdGlvbiByYW5nZSBCRUZPUkUKICAvLyB0aGUgRE1BIHdyaXRlIHNvIG5vIHN0YWxlIGxpbmVzIGV4aXN0LCB0aGVuIGludmFsaWRhdGUgYWdhaW4gQUZURVIgZWFjaAogIC8vIGJsb2NrIHNvIHRoZSBDUFUgc2VlcyB0aGUgYnl0ZXMgdGhlIGNvbnRyb2xsZXIgd3JvdGUuICBSb3VuZCB0byA2NC1ieXRlCiAgLy8gY2FjaGUtbGluZSBib3VuZGFyaWVzIGFzIHJlcXVpcmVkIGJ5IEludmFsaWRhdGVEYXRhQ2FjaGVSYW5nZSgpLgogIHsKICAgIFVJTlROIHN0YXJ0ID0gKFVJTlROKXNwdHIgJiB+KChVSU5UTikweDNGKTsKICAgIFVJTlROIGVuZCAgID0gKCgoVUlOVE4pc3B0ciArIGRhdGFfbGVuICsgMHgzRikgJiB+KChVSU5UTikweDNGKSk7CiAgICBJbnZhbGlkYXRlRGF0YUNhY2hlUmFuZ2UgKChWT0lEICopc3RhcnQsIGVuZCAtIHN0YXJ0KTsKICB9CgogIHdoaWxlIChkYXRhX2xlbiA+PSBibG9ja19zaXplKSB7CiAgICAvLyBvbmUgYmxvY2sgYXQgYSB0aW1lIChDTUQxNykKICAgIHJldCA9IG1tY19zZGhjaV9yZWFkKEluc3RhbmNlLT5NbWNEZXYsIChWT0lEICopc3B0ciwgKGRhdGFfYWRkciAvIGJsb2NrX3NpemUpLCAxKTsKICAgIGlmIChyZXQpIHsKICAgICAgREVCVUcoKEVGSV9EX0VSUk9SLCAiRmFpbGVkIFJlYWRpbmcgYmxvY2sgQCAleFxuIiwgKFVJTlROKShkYXRhX2FkZHIgLyBibG9ja19zaXplKSkpOwogICAgICByZXR1cm4gcmV0OwogICAgfQogICAgewogICAgICBVSU5UTiBzdGFydCA9IChVSU5UTilzcHRyICYgfigoVUlOVE4pMHgzRik7CiAgICAgIFVJTlROIGVuZCAgID0gKCgoVUlOVE4pc3B0ciArIGJsb2NrX3NpemUgKyAweDNGKSAmIH4oKFVJTlROKTB4M0YpKTsKICAgICAgSW52YWxpZGF0ZURhdGFDYWNoZVJhbmdlICgoVk9JRCAqKXN0YXJ0LCBlbmQgLSBzdGFydCk7CiAgICB9CiAgICBzcHRyICs9IGJsb2NrX3NpemU7CiAgICBkYXRhX2FkZHIgKz0gYmxvY2tfc2l6ZTsKICAgIGRhdGFfbGVuIC09IGJsb2NrX3NpemU7CiAgfQoKICByZXR1cm4gcmV0Owp9'
).decode('utf-8')
_pat = re.compile(r'STATIC UINT32 mmc_read\(BIO_INSTANCE \*Instance.*?\n\}\n', re.S)
s, _n = _pat.subn(lambda m: _new_mmc_read + '\n', s, count=1)
if _n != 1:
    print('MISSING mmc_read function for cache patch')
    sys.exit(1)
with open(p, 'w') as f:
    f.write(s)
print('manual cache maintenance mmc_read installed')

# 6g. QcomPlatformMmcLib: clock set failures must not ASSERT(0) (would hang
#     the whole firmware if a requested rate is not in the SoC clock table).
p = f'{pkg}/Library/PlatformMmcLib/QcomPlatformMmcLib.c'
with open(p) as f:
    s = f.read()
n = s.count('ASSERT(0);')
if n != 2:
    print('WARNING: expected 2 ASSERT(0) in QcomPlatformMmcLib, found', n)
s = s.replace('ASSERT(0);', '// [a57] clock failure is non-fatal')
with open(p, 'w') as f:
    f.write(s)


# 7. mark the microSD BlockIo as removable
p = f'{pkg}/Drivers/SdhciMMCHSDxe/MMCHS.c'
with open(p) as f:
    s = f.read()
old = '  Instance->BlockMedia.BlockSize = dev->card.block_size;\n  Instance->BlockMedia.LastBlock = dev->card.capacity/Instance->BlockMedia.BlockSize - 1;\n'
if old not in s:
    print('MISSING BlockMedia lines')
    sys.exit(1)
s = s.replace(old, old + '  Instance->BlockMedia.RemovableMedia = (config->slot == 2) ? TRUE : FALSE;\n')
with open(p, 'w') as f:
    f.write(s)

print('MSM8909Pkg patched for A57')
PYEOF

echo "===== 3. incremental build (CLEAN=1 forces clean) ====="
if [ "${CLEAN:-0}" = "1" ]; then rm -rf Build/a57; fi
./build.sh -d a57 -t GCC5 -r RELEASE -b 2>&1 | tee "$HOME/a57-build-inner.log"
echo "===== done: Build/a57/RELEASE_GCC5/boot.img ====="