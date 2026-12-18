_Head:
	/* Set _Entry address */
	adr	x1, _Payload

	/* Jump to the real code */
	b	_Start

	/* Fake Linux kernel header */

_StackBase0: //has to be 0 on some devices
	/* Text Offset */
	.quad 0

_StackSize0:
	/* Image Size */
	.quad 0

	/* Flags */
	.quad 0

	/* Reserved */
	.quad 0

	/* Reserved */
	.quad 0

	/* Reserved */
	.quad 0

	/* ARM64 Magic */
	.ascii "ARM\x64"

	/* Reserved */
	.long 0

	.ascii "EDK2-MSM"

_StackBase:
	/* Text Offset */
	.quad UEFI_BASE

_StackSize:
	/* Image Size */
	.quad UEFI_SIZE

/*
 * A57 boot stage log.
 *
 * The log lives at 0xBFFF8000, the area lk2nd uses for its ramoops
 * (scratch 0xA0100000 + 511 MiB - 512 KiB). lk2nd can dump it after a
 * reset with:
 *
 *   fastboot oem ramoops raw
 *   fastboot get_staged ramoops.bin
 *
 * Layout (64-bit words):
 *   0xBFFF8000 : magic "A57LOG01"
 *   0xBFFF8008 : last stage number
 *
 * Stage numbers:
 *   1 BootShim entered       2 copy to UEFI_BASE done
 *   3 about to jump to FD    4+ PrePi/Platform phases (C code)
 *
 * The write is followed by a cache clean so it survives the watchdog
 * reset that may follow a crash.
 */
.macro A57_LOG value
	movz	x9, #0xBFFF, lsl #16
	movk	x9, #0x8000
	movz	x13, #0x3541
	movk	x13, #0x4C37, lsl #16
	movk	x13, #0x474F, lsl #32
	movk	x13, #0x3130, lsl #48
	str	x13, [x9]		/* "A57LOG01" at +0x00 */
	movz	x14, #\value
	str	x14, [x9, #8]		/* stage at +0x08 */
	dc	civac, x9
.endm

_Start:
	A57_LOG 1

	/*
	 * A57 visual checkpoint #1 (light grey band) - only visible if the
	 * display happens to be scanning.
	 */
	movz	x10, #0x9000, lsl #16
	movk	x10, #0x1000
	movz	x11, #0x9000, lsl #16
	movk	x11, #0x9140
	movz	x12, #0x8080
	movk	x12, #0x8080, lsl #16
_HeartbeatStart:
	str	w12, [x10], #4
	cmp	x10, x11
	b.lo	_HeartbeatStart

	mov	x4, x1
	ldr	x5, _StackBase
	cmp	x4, x5
	beq	_Entry
	ldr	x6,	_StackSize

_CopyLoop:
	ldp	x2, x3, [x4], #16
	stp	x2, x3, [x5], #16
	subs	x6, x6, #16
	b.ne	_CopyLoop
	ldr	x5, _StackBase

	A57_LOG 2

	/*
	 * A57 visual checkpoint #2 (dark grey band).
	 */
	movz	x10, #0x9000, lsl #16
	movk	x10, #0x1000
	movz	x11, #0x9000, lsl #16
	movk	x11, #0x9140
	movz	x12, #0x4040
	movk	x12, #0x4040, lsl #16
_HeartbeatCopied:
	str	w12, [x10], #4
	cmp	x10, x11
	b.lo	_HeartbeatCopied

_Entry:
	A57_LOG 3
	br	x5

_Dead:
	/* We should never get here */
	b	_Dead

.text
.align 4

_Payload:
	/* Your code will get ran right after this binary */