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

# 6. target MMC library: SD slot 2, GPIO96 power, 50 MHz, no HS200
p = f'{pkg}/Library/TargetMmcSdhciLib/QcomTargetMmcSdhciLib.c'
with open(p) as f:
    s = f.read()
for a, b in [('SDC1_CLK_HDRV_CTL_OFF', 'SDC2_CLK_HDRV_CTL_OFF'),
             ('SDC1_CMD_HDRV_CTL_OFF', 'SDC2_CMD_HDRV_CTL_OFF'),
             ('SDC1_DATA_HDRV_CTL_OFF', 'SDC2_DATA_HDRV_CTL_OFF'),
             ('SDC1_CLK_PULL_CTL_OFF', 'SDC2_CLK_PULL_CTL_OFF'),
             ('SDC1_CMD_PULL_CTL_OFF', 'SDC2_CMD_PULL_CTL_OFF'),
             ('SDC1_DATA_PULL_CTL_OFF', 'SDC2_DATA_PULL_CTL_OFF')]:
    s = s.replace(a, b)
# remove local tlmm helper functions (GpioTlmmImplLib already provides these symbols)
s, n = re.subn(r'static void tlmm_set_pins\b.*?\n\}\n\nvoid tlmm_set_pull_ctrl\b.*?\n\}\n', '', s, count=1, flags=re.S)
if n != 1:
    print('failed to remove local TLMM helpers')
    sys.exit(1)
s, n = re.subn(r'(^[ \t]*)set_sdc_power_ctrl\(2\);[ \t]*$',
               r'\1// [a57] microSD VDD enable (vdd-gpio-en = TLMM GPIO96)\n'
               r'\1gGpioTlmm->DirectionOutput (96, 1);\n'
               r'\1gBS->Stall (20000);\n'
               r'\1set_sdc_power_ctrl(2);',
               s, count=1, flags=re.M)
if n != 1:
    print('failed to insert GPIO96 enable')
    sys.exit(1)
if 'config.max_clk_rate  = MMC_CLK_177MHZ;' not in s:
    print('MISSING max_clk_rate')
    sys.exit(1)
s = s.replace('config.max_clk_rate  = MMC_CLK_177MHZ;', 'config.max_clk_rate  = MMC_CLK_50MHZ;')
if 'config.hs200_support = 1;' not in s:
    print('MISSING hs200_support')
    sys.exit(1)
s = s.replace('config.hs200_support = 1;', 'config.hs200_support = 0;')
s, n = re.subn(r'^[ \t]*ASSERT_EFI_ERROR\("Hanging here.*\n',
               '\t\t// [a57] do not assert if the card is absent\n',
               s, flags=re.M)
if n != 1:
    print('failed to remove ASSERT')
    sys.exit(1)

# fixed-address diagnostics for the new SD stack (readable from lk2nd fastboot)
# 0xBFFD0100 = stage, +04 = InitSlot result, +08/+0C = GPIO96 ctl/io,
# +10 = SDC2 drive/pull, +14 = max_clk, +18 = hs200, +1C = slot,
# +20 = sdhc_base, +24 = pwr_irq, +28 = block size, +2C = card capacity
old_block = '\t// [a57] microSD VDD enable (vdd-gpio-en = TLMM GPIO96)\n\tgGpioTlmm->DirectionOutput (96, 1);\n\tgBS->Stall (20000);\n\tset_sdc_power_ctrl(2);\n'
new_block = (
    '\twritel (0x4D4D4301, 0xBFFD0100);\n'
    '\twritel (0, 0xBFFD0104);\n'
    '\twritel (0, 0xBFFD0108);\n'
    '\twritel (0, 0xBFFD010C);\n'
    '\twritel (0, 0xBFFD0110);\n'
    '\twritel (0, 0xBFFD0114);\n'
    '\twritel (0, 0xBFFD0118);\n'
    '\twritel (0, 0xBFFD011C);\n'
    '\twritel (0, 0xBFFD0120);\n'
    '\twritel (0, 0xBFFD0124);\n'
    '\twritel (0, 0xBFFD0128);\n'
    '\twritel (0, 0xBFFD012C);\n'
    '\t// [a57] microSD VDD enable (vdd-gpio-en = TLMM GPIO96)\n'
    '\tgGpioTlmm->DirectionOutput (96, 1);\n'
    '\tgBS->Stall (20000);\n'
    '\twritel (0x4D4D4302, 0xBFFD0100);\n'
    '\twritel (readl (0x01060000), 0xBFFD0108);\n'
    '\twritel (readl (0x01060004), 0xBFFD010C);\n'
    '\tset_sdc_power_ctrl(2);\n'
    '\twritel (0x4D4D4303, 0xBFFD0100);\n'
    '\twritel (readl (SDC2_HDRV_PULL_CTL), 0xBFFD0110);\n'
)
if old_block not in s:
    print('MISSING GPIO96 block for diagnostics')
    sys.exit(1)
s = s.replace(old_block, new_block)

old_cfg = 'config.hs400_support = 0;\n'
if old_cfg not in s:
    print('MISSING hs400 config line')
    sys.exit(1)
s = s.replace(old_cfg, old_cfg +
              '\twritel ((UINT32)config.max_clk_rate, 0xBFFD0114);\n'
              '\twritel ((UINT32)config.hs200_support, 0xBFFD0118);\n'
              '\twritel ((UINT32)config.slot, 0xBFFD011C);\n'
              '\twritel ((UINT32)config.sdhc_base, 0xBFFD0120);\n'
              '\twritel ((UINT32)config.pwr_irq, 0xBFFD0124);\n')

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