#!/bin/bash
# Canonical build script for OPPO A57 (16061), MSM8937/MSM8940.
# The sources/ tree is laid out exactly like the edk2-msm workspace root,
# so we copy it wholesale, then apply our modified SEC/DXE files on top.
set -e
cd $HOME/edk2-msm || exit 1
export PATH=$PATH:/usr/sbin
export USE_IASL=true

SRC="$HOME/uefi-on-oppo-a57/sources"

echo "===== 1. install ALL sources (whole tree copy) ====="
cp -r "$SRC"/* "$HOME/edk2-msm/"

echo "--- overlay modified SEC/DXE files onto QcomPkg ---"
# Our Pi.c / SimpleFbDxe.c live under Silicon/Qualcomm/msm8937 in sources/;
# the DSC still builds the QcomPkg copies, so overwrite them here.
cp "$SRC/Silicon/Qualcomm/msm8937/Pi.c" Silicon/Qualcomm/QcomPkg/PrePi/Pi.c
cp "$SRC/Silicon/Qualcomm/msm8937/SimpleFbDxe.c" Silicon/Qualcomm/QcomPkg/Drivers/SimpleFbDxe/SimpleFbDxe.c
cp "$SRC/tools/BootShim/BootShim-a57.S" tools/BootShim/BootShim.S
# [a57] mirror SerialPortLib DEBUG output into ramoops so DXE crash logs survive
cp "$SRC/Silicon/Qualcomm/QcomPkg/Library/FrameBufferSerialPortLib/FrameBufferSerialPortLib.c" Silicon/Qualcomm/QcomPkg/Library/FrameBufferSerialPortLib/FrameBufferSerialPortLib.c
# [a57] auto-reset instead of hanging on unhandled exception (APCS watchdog)
cp "$SRC/Silicon/Qualcomm/QcomPkg/Library/DefaultExceptionHandlerLib/AArch64/DefaultExceptionHandler.c" Common/edk2/ArmPkg/Library/DefaultExceptionHandlerLib/AArch64/DefaultExceptionHandler.c

echo "--- fingerprints (verify what got installed) ---"
md5sum Platform/OPPO/msm8937/a57.dsc \
       Platform/OPPO/msm8937/SdhcPlatformDxe/SdhcPlatformDxe.c \
       Platform/OPPO/msm8937/FdtBlob_compat/a57.dtb \
       Silicon/Qualcomm/msm8937/Library/PlatformPeiLib/PlatformPeiLib.inf

echo "===== 2. patch SdMmcPciHcDxe for soldered eMMC ====="
python3 - <<'PYEOF'
p = 'Common/edk2/MdeModulePkg/Bus/Pci/SdMmcPciHcDxe/SdMmcPciHci.c'
s = open(p).read()
old = """  if ((PresentState & BIT16) != 0) {
     *MediaPresent = TRUE;
   } else {
     *MediaPresent = FALSE;
   }"""
new = """  // [a57] soldered eMMC does not assert Card Inserted.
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

echo "===== 3. clean build ====="
rm -rf Build/a57
./build.sh -d a57 -t GCC5 -r RELEASE -b 2>&1 | tee "$HOME/a57-build-inner.log"
echo "===== done: Build/a57/RELEASE_GCC5/boot.img ====="