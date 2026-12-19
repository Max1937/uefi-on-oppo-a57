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

echo "===== 3. incremental build (CLEAN=1 forces clean) ====="
if [ "${CLEAN:-0}" = "1" ]; then rm -rf Build/a57; fi
./build.sh -d a57 -t GCC5 -r RELEASE -b 2>&1 | tee "$HOME/a57-build-inner.log"
echo "===== done: Build/a57/RELEASE_GCC5/boot.img ====="