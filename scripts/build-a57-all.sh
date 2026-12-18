#!/bin/bash
# Canonical build script for OPPO A57 (16061), MSM8937/MSM8940.
# Installs the A57/MSM8937 sources on top of edk2-msm, then does a clean rebuild.
# Based on scripts/build-mido-all.sh; hardware values come from
# blueyfish/android_kernel_oppo_msm8937 lineage-22.1 DTS.
set -e
cd $HOME/edk2-msm || exit 1
export PATH=$PATH:/usr/sbin
export USE_IASL=true

SRC="$HOME/uefi-on-xiaomi-mido/sources"
D=Platform/OPPO/msm8937
mkdir -p $D/SdhcPlatformDxe $D/ButtonsDxe $D/MmcProbe $D/Library/a57/PlatformMemoryMapLib $D/FdtBlob_compat Platform/Qualcomm/msm8937/Library/PlatformPrePiLib Silicon/Qualcomm/msm8937/Library/PlatformPrePiLib Silicon/Qualcomm/QcomPkg/PrePi Silicon/Qualcomm/QcomPkg/Drivers/SimpleFbDxe tools/BootShim configs/devices

echo "===== 1. install MSM8937 / A57 sources ====="
cp "$SRC/configs/msm8937.conf" configs/msm8937.conf
cp "$SRC/configs/devices/a57.conf" configs/devices/a57.conf
mkdir -p Platform/Qualcomm/msm8937
cp "$SRC/Platform/Qualcomm/msm8937/msm8937.dsc" Platform/Qualcomm/msm8937/msm8937.dsc
cp "$SRC/Platform/Qualcomm/msm8937/msm8937.fdf" Platform/Qualcomm/msm8937/msm8937.fdf
cp "$SRC/Platform/Qualcomm/msm8937/Apriori.fdf.inc" Platform/Qualcomm/msm8937/Apriori.fdf.inc
cp "$SRC/Platform/OPPO/msm8937/a57.dsc" $D/a57.dsc
cp "$SRC/Platform/OPPO/msm8937/a57.fdf.inc" $D/a57.fdf.inc
cp "$SRC/Platform/OPPO/msm8937/a57-startup.nsh" $D/a57-startup.nsh
cp "$SRC/Platform/OPPO/msm8937/FdtBlob_compat/a57.dtb" $D/FdtBlob_compat/a57.dtb
cp "$SRC/Platform/OPPO/msm8937/ButtonsDxe/"* $D/ButtonsDxe/
cp "$SRC/Platform/OPPO/msm8937/SdhcPlatformDxe/"* $D/SdhcPlatformDxe/
cp "$SRC/Platform/OPPO/msm8937/MmcProbe/"* $D/MmcProbe/
cp "$SRC/Platform/OPPO/msm8937/Library/a57/PlatformMemoryMapLib/"* $D/Library/a57/PlatformMemoryMapLib/
cp "$SRC/Silicon/Qualcomm/msm8937/platform.sh.inc" Silicon/Qualcomm/msm8937/platform.sh.inc
cp "$SRC/Silicon/Qualcomm/msm8937/Library/PlatformPrePiLib/PlatformUtils.h" Silicon/Qualcomm/msm8937/Library/PlatformPrePiLib/PlatformUtils.h
cp "$SRC/Silicon/Qualcomm/msm8937/Pi.c" Silicon/Qualcomm/QcomPkg/PrePi/Pi.c
cp "$SRC/Silicon/Qualcomm/msm8937/SimpleFbDxe.c" Silicon/Qualcomm/QcomPkg/Drivers/SimpleFbDxe/SimpleFbDxe.c
cp "$SRC/tools/BootShim/BootShim-a57.S" tools/BootShim/BootShim.S

echo "--- fingerprints ---"
md5sum $D/a57.dsc $D/SdhcPlatformDxe/SdhcPlatformDxe.c $D/FdtBlob_compat/a57.dtb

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

echo "===== 3. clean build ====="
rm -rf Build/a57
./build.sh -d a57 -t GCC5 -r RELEASE -b
echo "===== done: Build/a57/RELEASE_GCC5/boot.img ====="