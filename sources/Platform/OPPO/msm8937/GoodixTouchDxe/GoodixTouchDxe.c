/** @file
  Goodix GT1x touchscreen driver for OPPO A57 (16061).

  The A57 uses a Goodix GT5688-series touch controller on BLSP1 QUP3
  (I2C address 0x5D, 16-bit registers), panel 720x1280.  This driver does
  NOT use the QUP/BAM hardware I2C (unportable); instead it bit-bangs SDA/SCL
  on TLMM GPIO10/11, which is enough for the ~100 kHz Goodix register access.

  Hardware (from OPPO 16061 DTS + Goodix_gt5688/gt1x_oppo.c):
    - VDD 2.8V : TLMM GPIO93 (touchpanel-vdd, active high)
    - VDD 1.8V : pm8937_l6 (already enabled by lk2nd for the display)
    - RESET    : TLMM GPIO64
    - IRQ      : TLMM GPIO65 (input, no pull)
    - I2C SDA  : TLMM GPIO10 (blsp_i2c3)
    - I2C SCL  : TLMM GPIO11 (blsp_i2c3)

  GT1x protocol:
    - product id  @ 0x8140
    - touch status@ 0x814E  (bit7 = ready, bits[3:0] = finger count)
    - coordinates @ 0x814F  (8 bytes/finger: id, xlo, xhi, ylo, yhi, wlo, whi, rsvd)
    - write 0 to 0x814E to acknowledge / clear the IRQ

  Exposes EFI_ABSOLUTE_POINTER_PROTOCOL so SimpleInit's LVGL touch driver
  (src/gui/drivers/uefi_touch.c) can pick it up automatically.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>

#include <Protocol/AbsolutePointer.h>

// ---- TLMM GPIO helpers -------------------------------------------------------
// MSM TLMM config = 0x01000000 + n*0x1000 ; io = config + 4
// config bits: [1:0] pull, [4:2] func (0=GPIO), [8:6] drv, bit9 OE (0=output en)
// io bits: bit0 = IN, bit1 = OUT
#define A57_TLMM_BASE   0x01000000U
#define GPIO_CTL(n)     (A57_TLMM_BASE + (UINT32)(n) * 0x1000U)
#define GPIO_IO(n)      (GPIO_CTL(n) + 4U)

#define GT1X_GPIO_VDD   93
#define GT1X_GPIO_RST   64
#define GT1X_GPIO_IRQ   65
#define GT1X_GPIO_SDA   10
#define GT1X_GPIO_SCL   11

#define GT1X_I2C_ADDR   0x5DU   // 7-bit

// Fixed-address status word (immune to ramoops ring wrap). Read with
//   fastboot oem debug readl 0xBFFC0000
// 0x5453xxxx = progress, 0x54E0xxxx = error.
#define TOUCH_STATUS_ADDR  0xBFFC0000U
STATIC
VOID
TouchStatus (
  IN UINT32  Code
  )
{
  MmioWrite32 (TOUCH_STATUS_ADDR, Code);
}

STATIC
VOID
GpioConfigOutput (
  IN UINT32  Pin,
  IN BOOLEAN High
  )
{
  // GPIO function, no pull, output enabled (OE bit9 = 0)
  MmioWrite32 (GPIO_CTL (Pin), 0x0);
  MmioWrite32 (GPIO_IO (Pin), High ? 0x2U : 0x0U);
}

STATIC
VOID
GpioConfigInput (
  IN UINT32  Pin,
  IN BOOLEAN PullUp
  )
{
  // OE bit9 = 1 -> input; pull[1:0] = 3 for pull-up, 0 for no pull
  MmioWrite32 (GPIO_CTL (Pin), PullUp ? 0x203U : 0x200U);
}

STATIC
UINT32
GpioReadInput (
  IN UINT32  Pin
  )
{
  return MmioRead32 (GPIO_IO (Pin)) & 0x1U;
}

// ---- bit-banged I2C ----------------------------------------------------------
// Open-drain emulation: high = release to input (external pull-up), low = drive 0.
STATIC
VOID
I2cDelay (VOID)
{
  gBS->Stall (5);   // ~100 kHz half-period
}

STATIC
VOID
I2cSdaHigh (VOID) { GpioConfigInput (GT1X_GPIO_SDA, TRUE);  I2cDelay(); }
STATIC
VOID
I2cSdaLow  (VOID) { GpioConfigOutput (GT1X_GPIO_SDA, FALSE); I2cDelay(); }
STATIC
VOID
I2cSclHigh (VOID) { GpioConfigInput (GT1X_GPIO_SCL, TRUE);  I2cDelay(); }
STATIC
VOID
I2cSclLow  (VOID) { GpioConfigOutput (GT1X_GPIO_SCL, FALSE); I2cDelay(); }

STATIC
VOID
I2cStart (VOID)
{
  I2cSdaHigh();
  I2cSclHigh();
  I2cSdaLow();
  I2cSclLow();
}

STATIC
VOID
I2cStop (VOID)
{
  I2cSclLow();
  I2cSdaLow();
  I2cSclHigh();
  I2cSdaHigh();
}

// Returns TRUE if ACK received.
STATIC
BOOLEAN
I2cWriteByte (
  IN UINT8  Byte
  )
{
  UINTN i;
  BOOLEAN Ack;

  for (i = 0; i < 8; i++) {
    if (Byte & 0x80) I2cSdaHigh(); else I2cSdaLow();
    I2cSclHigh();
    I2cSclLow();
    Byte <<= 1;
  }
  // 9th clock: release SDA, sample ACK (0 = ACK)
  I2cSdaHigh();
  I2cSclHigh();
  Ack = (GpioReadInput (GT1X_GPIO_SDA) == 0);
  I2cSclLow();
  return Ack;
}

STATIC
UINT8
I2cReadByte (
  IN BOOLEAN  Ack
  )
{
  UINTN i;
  UINT8 data = 0;

  I2cSdaHigh();
  for (i = 0; i < 8; i++) {
    data <<= 1;
    I2cSclHigh();
    if (GpioReadInput (GT1X_GPIO_SDA)) data |= 1;
    I2cSclLow();
  }
  if (Ack) I2cSdaLow(); else I2cSdaHigh();
  I2cSclHigh();
  I2cSclLow();
  I2cSdaHigh();
  return data;
}

// ---- GT1x register access (16-bit register address, big-endian) --------------
STATIC
BOOLEAN
Gt1xWriteReg (
  IN UINT16  Reg,
  IN UINT8   *Buf,
  IN UINTN   Len
  )
{
  UINTN i;

  I2cStart();
  if (!I2cWriteByte ((UINT8)((GT1X_I2C_ADDR << 1) | 0))) { I2cStop(); return FALSE; }
  I2cWriteByte ((UINT8)(Reg >> 8));
  I2cWriteByte ((UINT8)(Reg & 0xFF));
  for (i = 0; i < Len; i++) I2cWriteByte (Buf[i]);
  I2cStop();
  return TRUE;
}

STATIC
BOOLEAN
Gt1xReadReg (
  IN  UINT16  Reg,
  OUT UINT8   *Buf,
  IN  UINTN   Len
  )
{
  UINTN i;

  I2cStart();
  if (!I2cWriteByte ((UINT8)((GT1X_I2C_ADDR << 1) | 0))) { I2cStop(); return FALSE; }
  I2cWriteByte ((UINT8)(Reg >> 8));
  I2cWriteByte ((UINT8)(Reg & 0xFF));
  // repeated start
  I2cStart();
  if (!I2cWriteByte ((UINT8)((GT1X_I2C_ADDR << 1) | 1))) { I2cStop(); return FALSE; }
  for (i = 0; i < Len; i++) Buf[i] = I2cReadByte (i < Len - 1);
  I2cStop();
  return TRUE;
}

// ---- AbsolutePointer protocol ------------------------------------------------
STATIC EFI_ABSOLUTE_POINTER_MODE  mTouchMode = {
  0, 0, 0,          // AbsoluteMinX/Y/Z
  720, 1280, 0,     // AbsoluteMaxX/Y/Z
  0                 // Attributes
};

STATIC EFI_EVENT  mTouchEvent;
STATIC UINT64     mLastX = 0, mLastY = 0;

STATIC
EFI_STATUS
EFIAPI
TouchReset (
  IN EFI_ABSOLUTE_POINTER_PROTOCOL  *This,
  IN BOOLEAN                        ExtendedReset
  )
{
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TouchGetState (
  IN  EFI_ABSOLUTE_POINTER_PROTOCOL  *This,
  OUT EFI_ABSOLUTE_POINTER_STATE     *State
  )
{
  UINT8 Status;
  UINT8 Data[8 * 5 + 2];
  UINTN Fingers;
  UINT16 X, Y;

  State->CurrentX      = mLastX;
  State->CurrentY      = mLastY;
  State->ActiveButtons = 0;

  // Read touch status. 0x814E: bit7=ready, bits[3:0]=finger count.
  if (!Gt1xReadReg (0x814E, &Status, 1)) {
    return EFI_DEVICE_ERROR;
  }
  if ((Status & 0x80) == 0 || (Status & 0x0F) == 0) {
    return EFI_NOT_READY;   // no new touch data
  }

  Fingers = Status & 0x0F;
  if (Fingers > 5) Fingers = 5;

  if (!Gt1xReadReg (0x814F, Data, (UINTN)(8 * Fingers + 2))) {
    return EFI_DEVICE_ERROR;
  }

  // First finger: id, xlo, xhi, ylo, yhi, ...
  X = (UINT16)(((UINT16)Data[2] << 8) | Data[1]);
  Y = (UINT16)(((UINT16)Data[4] << 8) | Data[3]);

  State->CurrentX      = X;
  State->CurrentY      = Y;
  State->ActiveButtons = EFI_ABSP_TouchActive;

  mLastX = X;
  mLastY = Y;

  // Acknowledge / clear the touch flag so the next sample can arrive.
  {
    UINT8 Zero = 0;
    Gt1xWriteReg (0x814E, &Zero, 1);
  }

  gBS->SignalEvent (mTouchEvent);
  return EFI_SUCCESS;
}

STATIC EFI_ABSOLUTE_POINTER_PROTOCOL  mTouchProtocol = {
  TouchReset,
  TouchGetState,
  NULL,          // WaitForInput, filled at entry
  &mTouchMode
};

// ---- init --------------------------------------------------------------------
STATIC
BOOLEAN
Gt1xInit (
  VOID
  )
{
  UINT8 Product[12];
  UINT8 Zero = 0;

  DEBUG ((DEBUG_ERROR, "[a57] touch: power on GPIO93/64/65\n"));

  TouchStatus (0x54530001);  // entered Gt1xInit

  // 2.8V VDD via GPIO93, then 1.8V (pm8937_l6) is already on from lk2nd
  GpioConfigOutput (GT1X_GPIO_VDD, TRUE);
  gBS->Stall (20000);
  TouchStatus (0x54530002);  // VDD on

  // select address sequence: IRQ low, reset low 2ms, reset high 8ms
  GpioConfigOutput (GT1X_GPIO_IRQ, FALSE);
  GpioConfigOutput (GT1X_GPIO_RST, FALSE);
  gBS->Stall (2000);
  GpioConfigOutput (GT1X_GPIO_RST, TRUE);
  gBS->Stall (8000);
  GpioConfigInput (GT1X_GPIO_IRQ, FALSE);   // IRQ input, no pull
  gBS->Stall (50000);
  TouchStatus (0x54530003);  // reset sequence done

  // Try to read product ID @ 0x8140 (12 bytes)
  if (!Gt1xReadReg (0x8140, Product, 12)) {
    TouchStatus (0x54E00001);  // no I2C ACK on product id read
    DEBUG ((DEBUG_ERROR, "[a57] touch: product id read FAILED (no I2C ACK)\n"));
    return FALSE;
  }
  TouchStatus (0x54530004);  // product id read OK
  DEBUG ((DEBUG_ERROR, "[a57] touch: product id: %a ver=0x%02x%02x\n",
          Product, Product[10], Product[11]));

  // Clear any pending touch flag
  Gt1xWriteReg (0x814E, &Zero, 1);
  TouchStatus (0x54530005);  // init complete
  return TRUE;
}

EFI_STATUS
EFIAPI
GoodixTouchDxeEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  EFI_HANDLE  Handle;

  DEBUG ((DEBUG_ERROR, "[a57] GoodixTouchDxe start\n"));
  TouchStatus (0x54530000);  // entry point reached

  if (!Gt1xInit()) {
    TouchStatus (0x54E00002);  // init failed
    DEBUG ((DEBUG_ERROR, "[a57] touch: init failed, no pointer installed\n"));
    return EFI_DEVICE_ERROR;
  }

  // WaitForInput must be an EVT_NOTIFY_WAIT event (per UEFI spec).
  // SimpleInit polls GetState() directly, but keep a valid event for other
  // consumers. EVT_NOTIFY_SIGNAL + NULL callback was rejected by this build.
  Status = gBS->CreateEvent (
                  EVT_NOTIFY_WAIT,
                  TPL_CALLBACK,
                  NULL, NULL,
                  &mTouchEvent
                  );
  if (EFI_ERROR (Status)) {
    TouchStatus (0x54E00004);  // CreateEvent failed
    DEBUG ((DEBUG_ERROR, "[a57] touch: CreateEvent failed %r\n", Status));
    return Status;
  }
  TouchStatus (0x54530005);  // event created (still 0x05 family)
  mTouchProtocol.WaitForInput = mTouchEvent;

  Handle = NULL;
  Status = gBS->InstallProtocolInterface (
                  &Handle,
                  &gEfiAbsolutePointerProtocolGuid,
                  EFI_NATIVE_INTERFACE,
                  &mTouchProtocol
                  );
  if (!EFI_ERROR (Status)) {
    TouchStatus (0x54530006);  // AbsolutePointer installed OK
  } else {
    TouchStatus (0x54E00003);  // install failed
  }
  DEBUG ((DEBUG_ERROR, "[a57] touch: install AbsolutePointer: %r\n", Status));
  return Status;
}
