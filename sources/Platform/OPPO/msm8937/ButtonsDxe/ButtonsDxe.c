/** @file
  Minimal GPIO button driver for OPPO A57 (a57), MSM8937.

  Design note: this build does NOT use a timer event. Timer-based sampling
  proved unreliable on this firmware (the 10 ms EVT_TIMER callback apparently
  never ran, so no key was ever produced). Instead we sample the GPIO inside
  ReadKeyStroke() and inside the WaitForKey notify function, which the
  consumer (BDS / the boot menu) calls continuously anyway.

  Hardware facts (measured):
    - /soc/gpio_keys/vol_up: gpios = <&tlmm 127 0x1>, linux,code = 0x73
      -> Volume Up on TLMM GPIO 127, active low, pull-up.
    - Power key is on PMIC PON (SPMI) - not supported here.
    - The DTS gpio_keys node defines vol_up on GPIO 127 and vol_down on GPIO 128,
      so we watch both; short press = Up/Down, long press = Enter.

  TLMM layout (platform/msm8937/include/platform/iomap.h in lk2nd):
    GPIO_CONFIG_ADDR(n)  = 0x1000000 + n * 0x1000
    GPIO_IN_OUT_ADDR(n)  = 0x1000000 + 0x4 + n * 0x1000   bit0 = input level

  Gesture: short press on 127 -> Up, on 128 -> Down; long press (>=800 ms) -> Enter.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>

#include <Protocol/SimpleTextIn.h>

#define TLMM_BASE_ADDR    0x01000000U

#define GPIO_CFG_ADDR(n)      (TLMM_BASE_ADDR + ((n) * 0x1000))
#define GPIO_IN_OUT_ADDR(n)   (TLMM_BASE_ADDR + 0x4 + ((n) * 0x1000))
#define GPIO_IN_BIT           0x1U
#define GPIO_OE_BIT           0x200U

#define GPIO_CFG_FUNC_GPIO    0x0U
#define GPIO_CFG_PULL_UP      0x3U

#define LONG_PRESS_US         800000U   // 800 ms
#define KEY_QUEUE_SIZE        16U

STATIC CONST UINTN mKeyPins[] = { 127, 128 };
/* [a57] 127 = Volume Up, 128 = Volume Down (per lk2nd gpio-keys DTS) */
STATIC CONST UINT16 mKeyShortScan[] = { SCAN_UP, SCAN_DOWN };
#define KEY_PIN_COUNT (sizeof (mKeyPins) / sizeof (mKeyPins[0]))

STATIC EFI_SIMPLE_TEXT_INPUT_PROTOCOL  mSimpleTextIn;

STATIC BOOLEAN  mKeyDown[KEY_PIN_COUNT];
STATIC UINTN    mPressStart[KEY_PIN_COUNT];

STATIC EFI_INPUT_KEY  mQueue[KEY_QUEUE_SIZE];
STATIC UINTN          mQueueHead;
STATIC UINTN          mQueueTail;

/*
 * [a57] PM8937 power key (KPDPWR) via SPMI PMIC arbiter v2.
 *
 * Stock DT: /soc/qcom,spmi@200f000/qcom,pm8937@0/qcom,power-on@800/qcom,pon_1
 *   linux,code = 0x74 (KEY_POWER).
 * PON peripheral base 0x800 -> SPMI peripheral ID 0x08, PON_INT_RT_STS
 * offset 0x10, KPDPWR status = bit0.
 *
 * Register flow copied from upstream lk2nd (msm8916-mainline/lk2nd):
 *   platform/msm_shared/spmi.c        (SPMI_CORE_V2 read command)
 *   dev/pmic/pm8x41/pm8x41.c          (pm8x41_reg_read / pwrkey status)
 * Reads use the observer (OBS) channel window at 0x02C00000.
 */
#define A57_SPMI_CORE_BASE    0x0200F000U   /* HW version + channel table */
#define A57_SPMI_OBS_BASE     0x02C00000U   /* observer channel registers */
#define A57_SPMI_MAX_PERIPH   256U
#define A57_SPMI_CHNL_STRIDE  0x8000U
#define A57_SPMI_PON_PERIPH   0x08U
#define A57_SPMI_PON_INT_RT   0x10U
#define A57_SPMI_VER_V2       0x20010000U

STATIC UINT8    mA57SpmiChnl[4096];
STATIC BOOLEAN  mA57SpmiReady;
STATIC UINT32   mA57SpmiVersion;
STATIC BOOLEAN  mA57PowerDown;

STATIC
BOOLEAN
A57SpmiInit (
  VOID
  )
{
  UINT32  Index;
  UINT32  Value;
  UINT32  Sid;
  UINT32  Ppid;

  if (mA57SpmiReady) {
    return TRUE;
  }

  mA57SpmiVersion = MmioRead32 (A57_SPMI_CORE_BASE);
  SetMem (mA57SpmiChnl, sizeof (mA57SpmiChnl), 0xFF);

  if (mA57SpmiVersion < A57_SPMI_VER_V2) {
    /* V1 arbiter does not use the channel lookup table; not supported here. */
    DEBUG ((DEBUG_ERROR, "[a57] SPMI: unexpected HW version 0x%08x, power key off\n", mA57SpmiVersion));
    return FALSE;
  }

  for (Index = 0; Index < A57_SPMI_MAX_PERIPH; Index++) {
    Value = MmioRead32 (A57_SPMI_CORE_BASE + 0x800 + 4 * Index);
    Sid   = (Value >> 16) & 0xF;
    Ppid  = (Value >> 8) & 0xFF;
    mA57SpmiChnl[(Sid << 8) | Ppid] = (UINT8)Index;
  }

  mA57SpmiReady = TRUE;
  DEBUG ((
    DEBUG_ERROR,
    "[a57] SPMI v=0x%08x chnl(PON)=%u\n",
    mA57SpmiVersion,
    mA57SpmiChnl[A57_SPMI_PON_PERIPH]
    ));
  return TRUE;
}

STATIC
INT32
A57SpmiReadPonStatus (
  VOID
  )
{
  UINT32  Channel;
  UINT32  Command;
  UINT32  Status;
  UINT32  Spin;
  UINT32  Value;

  if (!mA57SpmiReady) {
    return -1;
  }

  Channel = mA57SpmiChnl[A57_SPMI_PON_PERIPH];   /* slave id 0, peripheral 0x08 */
  if (Channel == 0xFF) {
    return -1;
  }

  MmioWrite32 (A57_SPMI_OBS_BASE + 0x04 + Channel * A57_SPMI_CHNL_STRIDE, 0);

  /* opcode 0x01 = EXT_REG_READ_LONG, offset 0x10, byte count 0 (1 byte). */
  Command = (0x01U << 27) | ((UINT32)A57_SPMI_PON_INT_RT << 4);
  MmioWrite32 (A57_SPMI_OBS_BASE + Channel * A57_SPMI_CHNL_STRIDE, Command);

  for (Spin = 0; Spin < 200000; Spin++) {
    Status = MmioRead32 (A57_SPMI_OBS_BASE + 0x08 + Channel * A57_SPMI_CHNL_STRIDE);
    if (Status != 0) {
      break;
    }
    CpuPause ();
  }

  if (Spin == 200000 || Status != 1) {
    DEBUG ((DEBUG_ERROR, "[a57] SPMI PON read failed, status=0x%08x; power key off\n", Status));
    mA57SpmiReady = FALSE;
    return -1;
  }

  Value = MmioRead32 (A57_SPMI_OBS_BASE + 0x18 + Channel * A57_SPMI_CHNL_STRIDE);
  return (INT32)(Value & 0xFF);
}

STATIC
VOID
QueuePush (
  IN CONST EFI_INPUT_KEY *Key
  )
{
  UINTN Next = (mQueueTail + 1) % KEY_QUEUE_SIZE;

  if (Next == mQueueHead) {
    return;
  }

  CopyMem (&mQueue[mQueueTail], (VOID *)Key, sizeof (EFI_INPUT_KEY));
  mQueueTail = Next;
}

STATIC
BOOLEAN
QueuePop (
  OUT EFI_INPUT_KEY *Key
  )
{
  if (mQueueHead == mQueueTail) {
    return FALSE;
  }

  CopyMem (Key, &mQueue[mQueueHead], sizeof (EFI_INPUT_KEY));
  mQueueHead = (mQueueHead + 1) % KEY_QUEUE_SIZE;
  return TRUE;
}

STATIC
BOOLEAN
PinPressed (
  IN UINTN Pin
  )
{
  //
  // active low with pull-up: 0 = pressed
  //
  return (BOOLEAN)((MmioRead32 (GPIO_IN_OUT_ADDR (Pin)) & GPIO_IN_BIT) == 0);
}

STATIC
VOID
SampleKeys (
  VOID
  )
{
  UINTN   Index;
  UINT64  Freq;
  UINT64  Now;

  Freq = GetPerformanceCounterProperties (NULL, NULL);
  Now  = GetPerformanceCounter ();

  for (Index = 0; Index < KEY_PIN_COUNT; Index++) {
    BOOLEAN Down = PinPressed (mKeyPins[Index]);

    if (Down && !mKeyDown[Index]) {
      mKeyDown[Index]    = TRUE;
      mPressStart[Index] = Now;
    } else if (!Down && mKeyDown[Index]) {
      EFI_INPUT_KEY Key;
      UINT64        Delta;
      UINT64        Us;

      mKeyDown[Index] = FALSE;

      Delta = Now - mPressStart[Index];
      Us    = (Freq != 0) ? DivU64x64Remainder (Delta * 1000000ULL, Freq, NULL) : 0;

      if (Us >= LONG_PRESS_US) {
        Key.ScanCode    = SCAN_NULL;
        Key.UnicodeChar = CHAR_CARRIAGE_RETURN;
        DEBUG ((DEBUG_ERROR, "[a57] key%u: long (%lu us) -> ENTER\n", mKeyPins[Index], Us));
      } else {
        Key.ScanCode    = mKeyShortScan[Index];
        Key.UnicodeChar = 0;
        DEBUG ((DEBUG_ERROR, "[a57] key%u: short (%lu us) -> %a\n", mKeyPins[Index], Us,
                (mKeyShortScan[Index] == SCAN_UP) ? "UP" : "DOWN"));
      }

      QueuePush (&Key);
    }
  }

  //
  // [a57] PMIC power key: poll PON_INT_RT_STS bit0 via SPMI, emit Enter once.
  //
  if (mA57SpmiReady) {
    INT32 Pon = A57SpmiReadPonStatus ();

    if (Pon >= 0) {
      BOOLEAN Pressed = (BOOLEAN)((Pon & 1) != 0);

      if (Pressed && !mA57PowerDown) {
        EFI_INPUT_KEY EnterKey;

        mA57PowerDown  = TRUE;
        EnterKey.ScanCode    = SCAN_NULL;
        EnterKey.UnicodeChar = CHAR_CARRIAGE_RETURN;
        QueuePush (&EnterKey);
        DEBUG ((DEBUG_ERROR, "[a57] power key -> ENTER\n"));
      } else if (!Pressed && mA57PowerDown) {
        mA57PowerDown = FALSE;
      }
    }
  }
}

STATIC
VOID
EFIAPI
WaitForKeyNotify (
  IN EFI_EVENT Event,
  IN VOID      *Context
  )
{
  SampleKeys ();

  if (mQueueHead != mQueueTail) {
    gBS->SignalEvent (Event);
  }
}

STATIC
EFI_STATUS
EFIAPI
ButtonsReset (
  IN EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This,
  IN BOOLEAN                         ExtendedVerification
  )
{
  mQueueHead = 0;
  mQueueTail = 0;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
ButtonsReadKeyStroke (
  IN  EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This,
  OUT EFI_INPUT_KEY                  *Key
  )
{
  if (Key == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  SampleKeys ();

  if (QueuePop (Key)) {
    return EFI_SUCCESS;
  }

  return EFI_NOT_READY;
}

STATIC
VOID
ConfigureKeyGpio (
  IN UINTN Pin
  )
{
  UINT32 Cfg;

  Cfg  = MmioRead32 (GPIO_CFG_ADDR (Pin));
  Cfg &= ~((0x3U << 2) | (0x3U << 0) | GPIO_OE_BIT);
  Cfg |= (GPIO_CFG_FUNC_GPIO << 2) | (GPIO_CFG_PULL_UP << 0);
  MmioWrite32 (GPIO_CFG_ADDR (Pin), Cfg);

  DEBUG (
    (DEBUG_ERROR, "[a57] ButtonsDxe: GPIO%u cfg=0x%08x level=%u\n",
     Pin, MmioRead32 (GPIO_CFG_ADDR (Pin)),
     MmioRead32 (GPIO_IN_OUT_ADDR (Pin)) & GPIO_IN_BIT)
    );
}

EFI_STATUS
EFIAPI
ButtonsDxeEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  EFI_HANDLE  Handle = NULL;
  UINTN       Index;

  DEBUG ((DEBUG_ERROR, "[a57] ButtonsDxe: start (poll-on-read)\n"));

  A57SpmiInit ();

  for (Index = 0; Index < KEY_PIN_COUNT; Index++) {
    ConfigureKeyGpio (mKeyPins[Index]);
  }

  mSimpleTextIn.Reset         = ButtonsReset;
  mSimpleTextIn.ReadKeyStroke = ButtonsReadKeyStroke;

  Status = gBS->CreateEvent (
                  EVT_NOTIFY_WAIT,
                  TPL_NOTIFY,
                  WaitForKeyNotify,
                  NULL,
                  &mSimpleTextIn.WaitForKey
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "[a57] ButtonsDxe: CreateEvent: %r\n", Status));
    return Status;
  }

  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gEfiSimpleTextInProtocolGuid,
                  &mSimpleTextIn,
                  NULL
                  );
  DEBUG ((DEBUG_ERROR, "[a57] ButtonsDxe: installed (%r)\n", Status));

  return Status;
}
