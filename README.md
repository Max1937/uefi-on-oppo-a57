# OPPO A57 UEFI 移植（MSM8937 / MSM8940）

> 本仓库是从 edk2-msm（mido / MSM8953 参考工程）独立导出的移植工程，目标设备为
> **OPPO A57（16061，MSM8937 / MSM8940，骁龙 430/435，8× Cortex-A53，3 GiB RAM）**。
>
> 一句话状态：**UEFI 已能在真机上通过 `fastboot boot` 临时启动，显示、Boot Menu / Shell、
> 音量键与电源键均可用；最小 ACPI 表已安装；正在打通 microSD 上的 ARM64 WinPE 引导。**
>
> 仓库地址：<https://github.com/Max1937/uefi-on-oppo-a57>

---

## 1. 当前状态

### 1.1 已经能用

| 能力 | 状态 | 说明 |
|---|---|---|
| `fastboot boot` 临时加载 UEFI | ✅ | 不改写 boot 分区，随时可回滚 |
| 显示 | ✅ | 720×1280，24bpp RGB888，复用 lk2nd cont_splash @ `0x90001000` |
| Boot Menu / UEFI Shell | ✅ | Renegade + SimpleInit UI |
| 音量上 / 下键 | ✅ | 短按移动，长按 ≥800 ms 当 Enter |
| 电源键 | ✅ | PM8937 PON 经 SPMI 读取，短按 → Enter |
| PrePi → DXE → BDS | ✅ | 静态内存图（无需解析 FDT）、GICv2、架构定时器 |
| 最小 ACPI 表 | ✅ | DSDT(8×CPU) / FADT(PSCI) / MADT(GICv2) / GTDT，由 `A57AcpiDxe` 安装 |
| SDCC1 (eMMC) / SDCC2 (microSD) 控制器 | ✅ | 时钟、HC 模式、软复位、`SdMmcPassThru` 均已打通 |
| 异常自动复位 | ✅ | 未处理异常时 dump 寄存器后写 APCS WDT 自动重启，不再死等 |

### 1.2 还在进行中

| 项 | 状态 | 说明 |
|---|---|---|
| eMMC 数据读写 | ⚠️ | 卡识别成功，CMD17 超时（mido 遗留问题，A57 上尚未验证） |
| microSD 识别 | ⚠️ | `SdDxe` 已加入，但 SD 槽供电（PM8937 L11/L12 + GPIO96）尚未在 UEFI 中开启 |
| Windows PE 引导 | ⚠️ | ARM64 Win10 PE 已放到 FAT32 SD 卡，尚未进入 PE |
| USB host (XHCI) | ❌ | 无主机控制器驱动，OTG U 盘暂不可用 |
| 触摸 | ❌ | Goodix GT1x 驱动尚未实现 |

---

## 2. 快速开始

### 2.1 硬件前提

- 手机已解锁 bootloader，`boot` 分区里已刷入 **lk2nd**（msm8952 target）。
  没有 lk2nd 就无法 `fastboot boot` UEFI；lk2nd 同时负责点亮屏幕并留下 cont_splash 缓冲。
- 一张 FAT32 microSD 卡（用于 WinPE 介质）。

### 2.2 构建

GitHub Actions 提供手动触发的构建工作流 `.github/workflows/build-a57.yml`（dispatch-only）：

1. 打开 <https://github.com/Max1937/uefi-on-oppo-a57/actions/workflows/build-a57.yml>
2. 点击 **Run workflow** → 选 `main` 分支
3. 完成后下载 `a57-uefi-firmware` 产物，其中包含 `boot-a57.img` 与 `SHA256SUMS`

本地构建需要 `~/edk2-msm`（`edk2-porting/edk2-msm`）源码树：

```bash
git clone --depth 1 https://github.com/edk2-porting/edk2-msm ~/edk2-msm
cd ~/edk2-msm
git submodule update --init --depth 1 \
    Common/edk2 Common/edk2-platforms \
    GPLDrivers/Library/SimpleInit Platform/EFI_Binaries
git -C Common/edk2 submodule update --init --depth 1 \
    BaseTools/Source/C/BrotliCompress/brotli \
    MdeModulePkg/Library/BrotliCustomDecompressLib/brotli \
    CryptoPkg/Library/OpensslLib/openssl
git -C GPLDrivers/Library/SimpleInit submodule update --init --depth 1
```

然后把本仓库放到 `~/uefi-on-oppo-a57` 并执行：

```bash
bash scripts/build-a57-all.sh
```

脚本会：同步 `sources/` 到 edk2-msm 树、用 `iasl` 把 `DSDT.asl` 编译成 `DsdtAml.c`、
增量编译，产物为 `out/boot-a57.img`。

### 2.3 启动（只临时启动）

```bash
fastboot boot boot-a57.img
```

**只使用 `fastboot boot`，不要 `fastboot flash boot`**，直到显示与存储都验证完成。
lk2nd 的 fastboot 支持 `fastboot boot`， reboot 后手机回到原系统。

---

## 3. 关键硬件参数（来自 OPPO A57 / 16061 设备树）

| 项目 | 值 |
|---|---|
| SoC | MSM8937 / MSM8940，8× Cortex-A53 |
| RAM | 3 GiB，`0x20000000` – `0xDFFFFFFF` |
| GICv2 | Distributor `0x0B000000`，CPU IF `0x0B002000` |
| 架构定时器 | 19.2 MHz，GSIV：secure 18 / non-secure 19 / virt 20 / hyp 17 |
| APCS 看门狗 | `0x0B017000`：RST `0x04`、EN `0x08`、STS `0x0C`、BARK `0x10`、BITE `0x14` |
| GCC / TLMM | `0x01800000` / `0x01000000` |
| UART | `0x078B0000`（BLSP1 UART2） |
| SDCC1 eMMC | SDHCI `0x07824900`，core `0x07824000` |
| SDCC2 microSD | SDHCI `0x07864900`，core `0x07864000`，卡检测 GPIO67，供电使能 GPIO96 |
| 显示 | cont_splash `0x90000000` + 20 MiB，720×1280，24bpp |
| 按键 | 音量上 GPIO127、音量下 GPIO128；电源键 PM8937 PON (SPMI periph 0x08) |
| SPMI v2 | core `0x0200F000`，chnls `0x02400000`，obs `0x02C00000`（映射 16 MiB） |
| UEFI FD | `0x8EE00000`，大小 `0x700000` |
| DTB 存放 | `0x9F200000` |
| Ramoops | `0xB0000000` + 8 MiB |
| A57 日志 | `0xBFF80000`，magic `A57LOG01`，stage @ `+8`，ASCII 环形缓冲 @ `+0x10` |

内存映射实现见 `sources/Platform/OPPO/msm8937/Library/a57/PlatformMemoryMapLib/PlatformMemoryMapLib.c`。

---

## 4. 调试与日志

固件在 lk2nd ramoops 区域写日志，重启后仍可读：

```bash
# 取 stage 号（0xBFF80008）
fastboot oem debug readl 0xBFF80008

# 取完整 ramoops（含 A57LOG01 ASCII 日志）
fastboot oem ramoops raw
fastboot get_staged a57_ramoops.bin

# 其他有用的 lk2nd 命令
fastboot oem debug spmi-regulators   # PMIC LDO 状态
fastboot oem debug readl 0x0200F000  # SPMI 版本
fastboot oem dtb                     # lk2nd 传入的 DTB
```

常用 stage 号：1–3 BootShim，4 `CEntryPoint`，5–10 `PlatformInitialize`，11 `PrePiMain`，
12/13 MemoryPeim 失败/成功，14 PlatformPeim，15 DecompressFirstFv，16 `LoadDxeCoreFromFv`
（正常终态，17 不再写），20–32 PrePi SEC asm，40–46 MemoryPeim，50–62 Pi.c。

日志按唯一阶段号打点，避免靠猜定位问题。

---

## 5. WinPE 引导

已验证镜像：`BYDJ-PE-v0.0.3.iso`，卷标 `CPRA_A64FRE_ZH-CN_DV5`，是 **ARM64 Windows 10 PE**
（`EFI\BOOT\BOOTAA64.EFI` 的 PE 机器类型为 `0xAA64`）。x86/x64 的 PE 无法在此 ARM 设备上运行。

PE 文件已放到 FAT32 microSD 卡根目录：

```
\EFI\BOOT\BOOTAA64.EFI
\EFI\Microsoft\Boot\BCD
\boot\boot.sdi
\sources\boot.wim
```

在安卓下该卡挂载于 `/storage/A52A-1D0C`（`vfat`，FAT32）。当前进度：`SdDxe` 已编入固件，
但 SD 槽的 PM8937 L11/L12 供电与 GPIO96 使能尚未在 UEFI 中初始化，因此 SimpleInit
还没有列出 SD 卡上的 WinPE 启动项。下一步是在 `SdhcPlatformDxe` 中补上 SPMI LDO 与 GPIO96
的初始化，再重新构建验证。

---

## 6. 仓库结构

```
sources/
  Platform/OPPO/msm8937/       # A57 设备层：DSC/FDF、按键、SDHC、ACPI、诊断应用
  Platform/Qualcomm/msm8937/   # SoC 层：DSC/FDF、PrePi、Pi.c
  Silicon/Qualcomm/msm8937/    # 平台库：内存初始化、帧缓冲、日志
  Silicon/Qualcomm/QcomPkg/    # 从上游覆盖的修改版组件（Pi.c / SimpleFbDxe / 异常处理等）
  tools/BootShim/              # BootShim-a57.S
scripts/build-a57-all.sh       # 构建脚本
.github/workflows/build-a57.yml # 手动触发构建
```

---

## 7. 注意事项

- 本项目只做临时启动验证，**不要用 `fastboot flash` 覆盖 boot 分区**。
- 开机画面依赖 lk2nd 已点亮面板；如果 lk2nd 没有留下扫描中的 framebuffer，
  还需要补 MDP/DSI 初始化。
- 原厂 DTB（3 个 DTB 的合集）中第 3 个（board-id 16061）与本设备匹配，
  放在 `sources/Platform/OPPO/msm8937/FdtBlob_compat/a57.dtb`。
- 本 README 描述的是 OPPO A57 的移植状态；仓库中仍保留 mido/MSM8953 的历史参考文件，
  仅供溯源，不参与 A57 构建。
