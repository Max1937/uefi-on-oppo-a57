# A57 UEFI port (MSM8937 / MSM8940, OPPO 16061)

This repository is an independent import of the mido (MSM8953 / Snapdragon 625) UEFI reference, plus a new **OPPO A57 (MSM8937/MSM8940, Snapdragon 430/435 class)** port skeleton.

## Status

This is an early bring-up skeleton, not a finished firmware.

- Copied the MSM8953/EDK2 structure and adapted it to MSM8937.
- Hardware facts come from `blueyfish/android_kernel_oppo_msm8937` branch `lineage-22.1`, especially:
  - `arch/arm64/boot/dts/qcom/msm8940-pmi8950-mtp_16061.dts`
  - `arch/arm64/boot/dts/qcom/oppo-msm8937/msm8937.dtsi`
  - `arch/arm64/boot/dts/qcom/oppo-msm8937/msm8940.dtsi`
  - `arch/arm64/boot/dts/qcom/oppo-msm8937/msm8937-mtp.dtsi`
  - `arch/arm64/boot/dts/qcom/msm8937.dtsi`
- A real A57 DTB is included at `sources/Platform/OPPO/a57/FdtBlob_compat/a57.dtb` (from local `dt/a57_stock.dtb`).

## Key A57 parameters

| Item | Value |
|---|---|
| SoC | MSM8937 / MSM8940 |
| CPU | 8x Cortex-A53, AArch64 |
| RAM | 3 GiB from `0x40000000` |
| GICv2 | Dist `0x0B000000`, CPU IF `0x0B002000` |
| Arch timer | 19.2 MHz, INTID 20 |
| Watchdog | `0x0B017000` |
| GCC | `0x01800000` |
| TLMM | `0x01000000` |
| MDSS/MDP | `0x01A00000` / `0x01A01000` |
| UART | `0x078B0000` (BLSP1 UART2, IRQ 108) |
| SDCC1/eMMC | SDHCI `0x07824900`, core `0x07824000` |
| SDCC2/SD | SDHCI `0x07864900`, core `0x07864000` |
| cont_splash | `0x90000000`, 20 MiB |
| Panel | 720x1280, 24bpp, single DSI video |
| Buttons | vol_up GPIO 127, vol_down GPIO 128, active low |
| Ramoops | `0xB0000000 + 0x800000` |
| A57 overrides | ADSP `0x8D200000+0x1200000`, WCNSS `0x8E400000+0x700000` |

## Build

```bash
git clone https://github.com/Max1937/uefi-on-xiaomi-mido.git
cd uefi-on-xiaomi-mido

# The build script expects ~/edk2-msm (edk2-porting/edk2-msm) and ~/uefi-on-xiaomi-mido
bash scripts/build-a57-all.sh
```

Output:

```text
~/edk2-msm/Build/a57/RELEASE_GCC5/boot.img
```

Boot only via RAM:

```bash
fastboot boot boot.img
```

Do not flash until storage and display are verified.

## Caveats

- eMMC data path is inherited from mido and still experimental; mido itself had CMD17 timeouts.
- The DTB is a real A57 DTB, but the UEFI package currently runs DSDT-less; the DTB is for lk2nd/SimpleInit handoff.
- Framebuffer uses the stock `cont_splash_mem` region. Panel init is expected to be done by lk2nd; if lk2nd does not leave the panel scanning, further MDP/DSI programming is required.
- MSM8937 SDCC clock offsets are assumed close to MSM8953; verify against `gcc-msm8937.c` before relying on microSD.

## Build status (verified)

GitHub Actions workflow `.github/workflows/build-a57.yml` builds successfully:

- Run 37 (2026-12-18): **success**
- Artifact `a57-uefi-firmware` contains:
  - `boot-a57.img` — 6,500,352 bytes, valid `ANDROID!` boot image
  - `SHA256SUMS`
- Firmware volume: `FVMAIN_COMPACT [78%Full] 7340032 total, 5788312 used`

Download from:
https://github.com/Max1937/uefi-on-xiaomi-mido/actions/runs/50297667240

The workflow is dispatch-only (manual). The `build.sh` tail step calls `fastboot`
which is not installed on the runner; that message is harmless because the image
is produced before it.

## Test on device

```bash
fastboot boot boot-a57.img
```

Only `fastboot boot` (RAM) first. Never flash until display/storage are verified.