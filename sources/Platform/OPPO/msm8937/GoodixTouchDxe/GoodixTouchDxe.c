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

// MSM TLMM: OE bit9 = 1 means OUTPUT ENABLE, 0 means input.
// (Confirmed by lk2nd tlmm.c: TLMM_CFG_OE=BIT(9), output_enable sets it.)
#define GPIO_OE_BIT  0x200U

STATIC
VOID
GpioConfigOutput (
  IN UINT32  Pin,
  IN BOOLEAN High
  )
{
  // GPIO function, no pull, OUTPUT (OE bit9 = 1)
  MmioWrite32 (GPIO_CTL (Pin), GPIO_OE_BIT);
  MmioWrite32 (GPIO_IO (Pin), High ? 0x2U : 0x0U);
}

STATIC
VOID
GpioConfigInput (
  IN UINT32  Pin,
  IN BOOLEAN PullUp
  )
{
  // INPUT (OE bit9 = 0); pull[1:0] = 3 for pull-up, 0 for no pull
  MmioWrite32 (GPIO_CTL (Pin), PullUp ? 0x3U : 0x0U);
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
  gBS->Stall (20);   // ~25 kHz, slow and robust for long bit-banged lines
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

STATIC CONST UINT8  mGt1xCfg[] = {
  0x09, 0xD0, 0x02, 0x00, 0x05, 0x0A, 0x34, 0x21, 0x08, 0x00, 0x44, 0x0A,
  0x55, 0x32, 0x61, 0x11, 0x00, 0x00, 0x11, 0x10, 0x14, 0x14, 0x14, 0x22,
  0x09, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x96, 0x00,
  0x2F, 0x34, 0x00, 0x00, 0x00, 0x00, 0x00, 0xBE, 0x5A, 0x46, 0x8C, 0x2C,
  0x0D, 0x31, 0x33, 0xA2, 0x07, 0x20, 0x3A, 0x60, 0x9A, 0x43, 0x24, 0x00,
  0x2D, 0x28, 0x67, 0xC8, 0x14, 0x03, 0x28, 0x42, 0x54, 0xBB, 0x32, 0xA0,
  0x3C, 0x8C, 0x47, 0x80, 0x51, 0x76, 0x5C, 0x6F, 0x00, 0x00, 0x00, 0x18,
  0x58, 0x00, 0x00, 0xF0, 0x4B, 0x3B, 0xCC, 0xCF, 0x17, 0xA0, 0x01, 0xDA,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x34, 0x50, 0x50,
  0x98, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA1, 0x07, 0x32, 0x30,
  0x37, 0x28, 0x32, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0A, 0x07, 0x04, 0x01,
  0x0B, 0x08, 0x05, 0x02, 0x0C, 0x09, 0x06, 0x03, 0x0D, 0xFF, 0x00, 0x0B,
  0x04, 0x0A, 0x05, 0x09, 0x03, 0x08, 0x01, 0x07, 0x02, 0x06, 0x17, 0x11,
  0x16, 0x10, 0x15, 0x0F, 0x14, 0x0E, 0x13, 0x0D, 0x12, 0x0C, 0xFF, 0xFF,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x3C, 0x3C, 0x08, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x34, 0x00, 0x01, 0x00,
  0x00, 0xFD, 0x9E, 0x44, 0x33, 0x02, 0xA2, 0x07, 0x3A, 0x00, 0x14, 0x00,
  0x85, 0x20, 0x46, 0x41, 0x00, 0x00, 0x77, 0x13, 0x08, 0x83, 0x01,
};

STATIC CONST UINT8  mGt1xNoiseCfg[] = {
  0x0A, 0xD0, 0x02, 0x00, 0x05, 0x0A, 0x34, 0x21, 0x08, 0x00, 0x44, 0x0A,
  0x55, 0x32, 0xE1, 0x11, 0x00, 0x00, 0x11, 0x10, 0x14, 0x14, 0x14, 0x22,
  0x09, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x96, 0x00,
  0x2F, 0x34, 0x00, 0x00, 0x00, 0x00, 0x00, 0xBE, 0x5A, 0x46, 0x8C, 0x2C,
  0x0D, 0x84, 0x86, 0x0E, 0x04, 0x20, 0x3A, 0x60, 0x99, 0x43, 0xA4, 0x00,
  0x2D, 0x50, 0x9B, 0xCC, 0x14, 0x02, 0x28, 0x41, 0x54, 0xA7, 0x5C, 0x97,
  0x68, 0x89, 0x75, 0x80, 0x81, 0x77, 0x8E, 0x71, 0x00, 0x00, 0x00, 0x18,
  0x58, 0x00, 0x00, 0xF0, 0x4B, 0x3B, 0xCC, 0xFF, 0x17, 0xA0, 0x01, 0xDA,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x34, 0x50, 0x50,
  0x98, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA1, 0x07, 0x32, 0x30,
  0x37, 0x28, 0x32, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0A, 0x07, 0x04, 0x01,
  0x0B, 0x08, 0x05, 0x02, 0x0C, 0x09, 0x06, 0x03, 0x0D, 0xFF, 0x00, 0x0B,
  0x04, 0x0A, 0x05, 0x09, 0x03, 0x08, 0x01, 0x07, 0x02, 0x06, 0x17, 0x11,
  0x16, 0x10, 0x15, 0x0F, 0x14, 0x0E, 0x13, 0x0D, 0x12, 0x0C, 0xFF, 0xFF,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x3C, 0x3C, 0x08, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x34, 0x00, 0x01, 0x00,
  0x00, 0xFD, 0x9E, 0x44, 0x33, 0x02, 0xA2, 0x07, 0x3A, 0x00, 0x14, 0x00,
  0x85, 0x20, 0x46, 0x41, 0x00, 0x00, 0x77, 0x13, 0x9E, 0x87, 0x01,
};

STATIC
BOOLEAN
Gt1xWriteReg (
  IN UINT16  Reg,
  IN UINT8   *Buf,
  IN UINTN   Len
  );

// GT1x reset status command: 0x8041..0x8043 = 00 56 AA, then 0x8040 = AA.
STATIC
VOID
Gt1xSetResetStatus (VOID)
{
  UINT8 V[4] = { 0xAA, 0x00, 0x56, 0xAA };
  Gt1xWriteReg (0x8041, &V[1], 3);
  Gt1xWriteReg (0x8040, &V[0], 1);
}

// Send a GT1x configuration block (normal/noise) to 0x8050 with checksum.
STATIC
BOOLEAN
Gt1xSendConfigArray (
  IN CONST UINT8  *Src,
  IN UINTN         Len
  )
{
  UINT8   Cfg[256];
  UINTN   i;
  UINT16  Sum;
  BOOLEAN Ok;

  if (Len < 4 || Len > sizeof (Cfg)) return FALSE;
  for (i = 0; i < Len; i++) Cfg[i] = Src[i];
  Sum = 0;
  for (i = 0; i < Len - 3; i += 2) {
    Sum = (UINT16)(Sum + (((UINT16)Cfg[i] << 8) | Cfg[i + 1]));
  }
  Sum = (UINT16)(0 - Sum);
  Cfg[Len - 3] = (UINT8)(Sum >> 8);
  Cfg[Len - 2] = (UINT8)(Sum & 0xFF);
  Cfg[Len - 1] = 0x01;

  Ok = Gt1xWriteReg (0x8050, Cfg, Len);
  if (Ok) gBS->Stall (200000);   // 200 ms for the chip to store config
  return Ok;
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
  if (!I2cWriteByte ((UINT8)((GT1X_I2C_ADDR << 1) | 0))) goto fail;
  if (!I2cWriteByte ((UINT8)(Reg >> 8))) goto fail;
  if (!I2cWriteByte ((UINT8)(Reg & 0xFF))) goto fail;
  for (i = 0; i < Len; i++) {
    if (!I2cWriteByte (Buf[i])) goto fail;
  }
  I2cStop();
  return TRUE;
fail:
  I2cStop();
  return FALSE;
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
  if (!I2cWriteByte ((UINT8)((GT1X_I2C_ADDR << 1) | 0))) goto fail;
  if (!I2cWriteByte ((UINT8)(Reg >> 8))) goto fail;
  if (!I2cWriteByte ((UINT8)(Reg & 0xFF))) goto fail;
  // repeated start
  I2cStart();
  if (!I2cWriteByte ((UINT8)((GT1X_I2C_ADDR << 1) | 1))) goto fail;
  for (i = 0; i < Len; i++) Buf[i] = I2cReadByte (i < Len - 1);
  I2cStop();
  return TRUE;
fail:
  I2cStop();
  return FALSE;
}

// Scan all 7-bit I2C addresses for a real ACK. Store a bitmap in the
// diagnostic word: bit n set means address n ACKed the address byte.
// Also read back 0x8140 at each ACKing address to find a Goodix with valid data.
STATIC
VOID
Gt1xI2cScan (VOID)
{
  UINTN  Addr;
  UINT8  Buf[12];
  UINT32 AckMask = 0;
  UINT32 GoodMask = 0;
  UINT8  Sum;
  UINTN  i;

  for (Addr = 0x08; Addr < 0x78; Addr++) {
    I2cStart();
    if (I2cWriteByte ((UINT8)(Addr << 1))) {
      AckMask |= (1U << (Addr & 0x1F));
      // Try reading 12 bytes at 0x8140 from this address.
      I2cWriteByte (0x81);
      I2cWriteByte (0x40);
      I2cStart();
      if (I2cWriteByte ((UINT8)((Addr << 1) | 1))) {
        for (i = 0; i < 12; i++) Buf[i] = I2cReadByte (i < 11);
        Sum = 0;
        for (i = 0; i < 12; i++) Sum = (UINT8)(Sum + Buf[i]);
        if (Sum == 0 && (Buf[0] != 0 || Buf[1] != 0 || Buf[2] != 0)) {
          GoodMask |= (1U << (Addr & 0x1F));
          MmioWrite32 (0xBFFC0050, ((UINT32)Buf[0] << 24) | ((UINT32)Buf[1] << 16) |
                                    ((UINT32)Buf[2] << 8)  | (UINT32)Buf[3]);
        }
      }
    }
    I2cStop();
  }
  MmioWrite32 (0xBFFC0048, AckMask);
  MmioWrite32 (0xBFFC004C, GoodMask);
}

// ---- GT1x version and firmware request handling --------------------------------
STATIC
BOOLEAN
Gt1xIsNumOrChar (
  IN UINT8  C
  )
{
  return ((C >= '0' && C <= '9') || (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z'));
}

// Read + validate the 12-byte version block (double read, checksum, product id).
STATIC
BOOLEAN
Gt1xReadVersion (
  OUT UINT8  *Out
  )
{
  UINT8   Buf[12];
  UINT8   Cnf[12];
  UINT8   Sum;
  UINTN   i;
  UINTN   Retry;
  BOOLEAN Same;
  BOOLEAN Good;

  for (Retry = 0; Retry < 5; Retry++) {
    Same = FALSE;
    Good = FALSE;
    if (Gt1xReadReg (0x8140, Buf, 12)) {
      MmioWrite32 (0xBFFC0020, (UINT32)Buf[0] | ((UINT32)Buf[1] << 8) |
                                ((UINT32)Buf[2] << 16) | ((UINT32)Buf[3] << 24));
      MmioWrite32 (0xBFFC0024, (UINT32)Buf[4] | ((UINT32)Buf[5] << 8) |
                                ((UINT32)Buf[6] << 16) | ((UINT32)Buf[7] << 24));
      MmioWrite32 (0xBFFC0028, (UINT32)Buf[8] | ((UINT32)Buf[9] << 8) |
                                ((UINT32)Buf[10] << 16) | ((UINT32)Buf[11] << 24));
      gBS->Stall (5000);
      if (Gt1xReadReg (0x8140, Cnf, 12)) {
        Same = TRUE;
        for (i = 0; i < 12; i++) {
          if (Buf[i] != Cnf[i]) { Same = FALSE; break; }
        }
      }
      if (Same) {
        Sum = 0;
        for (i = 0; i < 12; i++) Sum = (UINT8)(Sum + Buf[i]);
        Good = (Sum == 0) &&
               Gt1xIsNumOrChar (Buf[0]) &&
               Gt1xIsNumOrChar (Buf[1]) &&
               Gt1xIsNumOrChar (Buf[2]) &&
               (Buf[10] != 0xFF);
      }
    }
    MmioWrite32 (0xBFFC002C, (Good ? 1U : 0U) | (Same ? 0x100U : 0U));
    if (Good) {
      for (i = 0; i < 12; i++) Out[i] = Buf[i];
      return TRUE;
    }
    gBS->Stall (100000);
  }
  return FALSE;
}

// Handle GT1x firmware requests (0x8044 = config request, 0x804B = noise bits).
STATIC
VOID
Gt1xHandleRequest (VOID)
{
  UINT8   Rqst = 0;
  UINT8   Noise = 0;
  UINT8   Respond = 0;
  UINT32  Evt = 0;

  if (Gt1xReadReg (0x8044, &Rqst, 1)) {
    MmioWrite32 (0xBFFC0030, (UINT32)Rqst);
    if ((Rqst & 0x0F) == 0x01) {   // GTP_RQST_CONFIG
      if (Gt1xSendConfigArray (mGt1xCfg, sizeof (mGt1xCfg))) {
        Respond = 0x00;             // GTP_RQST_RESPONDED
        Gt1xWriteReg (0x8044, &Respond, 1);
        Evt |= 0x1;
      } else {
        Evt |= 0x100;
      }
    }
  } else {
    MmioWrite32 (0xBFFC0030, 0xDEAD0000);
  }

  if (Gt1xReadReg (0x804B, &Noise, 1)) {
    MmioWrite32 (0xBFFC0034, (UINT32)Noise);
    if ((Noise & 0x20) == 0x20) {
      Gt1xSendConfigArray (mGt1xNoiseCfg, sizeof (mGt1xNoiseCfg));
      Evt |= 0x200;
    } else if ((Noise & 0x40) == 0x40) {
      Gt1xSendConfigArray (mGt1xCfg, sizeof (mGt1xCfg));
      Evt |= 0x400;
    }
  } else {
    MmioWrite32 (0xBFFC0034, 0xDEAD0000);
  }
  MmioWrite32 (0xBFFC003C, Evt);
}

// ---- AbsolutePointer protocol ------------------------------------------------
STATIC EFI_ABSOLUTE_POINTER_MODE  mTouchMode = {
  0, 0, 0,          // AbsoluteMinX/Y/Z
  720, 1280, 0,     // AbsoluteMaxX/Y/Z
  0                 // Attributes
};

STATIC UINT64     mLastX = 0, mLastY = 0;
STATIC UINT32     mTouchCalls = 0;
STATIC UINT32     mTouchHits  = 0;
STATIC UINT32     mStuckTries = 0;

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
  UINT8  Zero = 0;

  mTouchCalls++;
  MmioWrite32 (0xBFFC0004, mTouchCalls);   // GetState call counter

  State->CurrentX      = mLastX;
  State->CurrentY      = mLastY;
  State->ActiveButtons = 0;

  // Read touch status. 0x814E: bit7=ready, bits[3:0]=finger count.
  if (!Gt1xReadReg (0x814E, &Status, 1)) {
    MmioWrite32 (0xBFFC0008, 0xDEAD0000);  // I2C read failed
    return EFI_DEVICE_ERROR;
  }
  MmioWrite32 (0xBFFC0008, (UINT32)Status); // raw last status byte

  if (Status == 0x00) {
    // GT1x: status 0 = IRQ_FW_CONFIG (firmware/config not ready).
    // Service pending requests, throttled so polling stays cheap.
    mStuckTries++;
    MmioWrite32 (0xBFFC0040, mStuckTries);
    if (mStuckTries == 1 || (mStuckTries % 500) == 0) {
      Gt1xHandleRequest ();
    }
    return EFI_NOT_READY;
  }
  if ((Status & 0x80) == 0) {
    // No new data; ack the status as the vendor driver does.
    Gt1xWriteReg (0x814E, &Zero, 1);
    return EFI_NOT_READY;
  }

  Fingers = Status & 0x0F;
  if (Fingers == 0) {
    Gt1xWriteReg (0x814E, &Zero, 1);
    return EFI_NOT_READY;
  }
  if (Fingers > 5) Fingers = 5;

  if (!Gt1xReadReg (0x814F, Data, (UINTN)(8 * Fingers + 2))) {
    return EFI_DEVICE_ERROR;
  }

  // First finger: id, xlo, xhi, ylo, yhi, ...
  X = (UINT16)(((UINT16)Data[2] << 8) | Data[1]);
  Y = (UINT16)(((UINT16)Data[4] << 8) | Data[3]);

  MmioWrite32 (0xBFFC000C, ((UINT32)X << 16) | Y);       // last X/Y
  MmioWrite32 (0xBFFC0014, ((UINT32)Data[0] << 24) | ((UINT32)Data[1] << 16) |
                           ((UINT32)Data[2] << 8)  | (UINT32)Data[3]);
  MmioWrite32 (0xBFFC0018, ((UINT32)Data[4] << 24) | ((UINT32)Data[5] << 16) |
                           ((UINT32)Data[6] << 8)  | (UINT32)Data[7]);
  mStuckTries = 0;
  mTouchHits++;
  MmioWrite32 (0xBFFC0010, mTouchHits);                  // touch report count

  State->CurrentX      = X;
  State->CurrentY      = Y;
  State->ActiveButtons = EFI_ABSP_TouchActive;

  mLastX = X;
  mLastY = Y;

  // Acknowledge / clear the touch flag so the next sample can arrive.
  Gt1xWriteReg (0x814E, &Zero, 1);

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
  UINT8 St = 0;
  UINTN i;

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

  // GT1x reset-status command (needed before reading version / sending config)
  Gt1xSetResetStatus ();
  gBS->Stall (10000);
  TouchStatus (0x54530008);  // reset-status command sent

  // Service any firmware request already pending (0x8044/0x804B)
  Gt1xHandleRequest ();

  // Read + validate version (12 bytes) with retries.  The vendor driver
  // continues even when this fails, so do the same and record diagnostics.
  for (i = 0; i < 12; i++) Product[i] = 0;
  if (Gt1xReadVersion (Product)) {
    TouchStatus (0x54530004);  // version read OK
    DEBUG ((DEBUG_ERROR,
            "[a57] touch: product id %02x %02x %02x %02x ver=0x%02x%02x\n",
            Product[0], Product[1], Product[2], Product[3],
            Product[10], Product[11]));
  } else {
    MmioWrite32 (0xBFFC0044, 0xBAD00001);
    DEBUG ((DEBUG_ERROR, "[a57] touch: version read/check FAILED, continuing\n"));
  }

  // Send the 239-byte GT1x config (same array as the OPPO kernel driver).
  if (!Gt1xSendConfigArray (mGt1xCfg, sizeof (mGt1xCfg))) {
    TouchStatus (0x54E00005);  // config send failed (I2C NACK)
    DEBUG ((DEBUG_ERROR, "[a57] touch: config send FAILED\n"));
    return FALSE;
  }
  TouchStatus (0x54530007);  // config sent OK

  // Handle any noise/config requests triggered by the new config.
  Gt1xHandleRequest ();

  // Clear any pending touch flag and record the post-init status byte.
  Gt1xWriteReg (0x814E, &Zero, 1);
  if (Gt1xReadReg (0x814E, &St, 1)) {
    MmioWrite32 (0xBFFC0038, (UINT32)St);
  } else {
    MmioWrite32 (0xBFFC0038, 0xDEAD0000);
  }

  // Diagnostic: scan the bus AFTER init to confirm which address ACKs.
  Gt1xI2cScan ();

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
  {
    UINTN i;
    for (i = 4; i <= 0x44; i += 4) MmioWrite32 (0xBFFC0000 + i, 0);
  }
  TouchStatus (0x54530000);  // entry point reached

  if (!Gt1xInit()) {
    TouchStatus (0x54E00002);  // init failed
    DEBUG ((DEBUG_ERROR, "[a57] touch: init failed, no pointer installed\n"));
    return EFI_DEVICE_ERROR;
  }

  // This is a polling device: SimpleInit calls GetState() directly and never
  // uses WaitForInput.  The UEFI spec allows WaitForInput == NULL for polling
  // devices, and CreateEvent with a NULL callback is rejected by this build,
  // so leave WaitForInput NULL (mTouchProtocol is zero-initialised that way).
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
