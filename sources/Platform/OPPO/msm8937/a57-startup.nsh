echo "=== a57: enable SD card VDD (GPIO96 -> output high) ==="
mm 0x01060000 0x00000000 1 4
mm 0x01060004 0x00000002 1 4
echo "=== rescan devices ==="
connect -r
map -r

echo "=== try boot WinPE from each fsN: ==="
if exist fs0:\EFI\BOOT\BOOTAA64.EFI fs0:\EFI\BOOT\BOOTAA64.EFI
if exist fs1:\EFI\BOOT\BOOTAA64.EFI fs1:\EFI\BOOT\BOOTAA64.EFI
if exist fs2:\EFI\BOOT\BOOTAA64.EFI fs2:\EFI\BOOT\BOOTAA64.EFI
if exist fs3:\EFI\BOOT\BOOTAA64.EFI fs3:\EFI\BOOT\BOOTAA64.EFI
if exist fs4:\EFI\BOOT\BOOTAA64.EFI fs4:\EFI\BOOT\BOOTAA64.EFI
if exist fs5:\EFI\BOOT\BOOTAA64.EFI fs5:\EFI\BOOT\BOOTAA64.EFI
if exist fs6:\EFI\BOOT\BOOTAA64.EFI fs6:\EFI\BOOT\BOOTAA64.EFI
if exist fs7:\EFI\BOOT\BOOTAA64.EFI fs7:\EFI\BOOT\BOOTAA64.EFI
if exist fs8:\EFI\BOOT\BOOTAA64.EFI fs8:\EFI\BOOT\BOOTAA64.EFI
if exist fs9:\EFI\BOOT\BOOTAA64.EFI fs9:\EFI\BOOT\BOOTAA64.EFI

echo "=== WinPE not found. Screenshot the map list above. ==="
