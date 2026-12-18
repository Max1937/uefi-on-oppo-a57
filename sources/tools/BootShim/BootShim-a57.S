_Head:
	adr	x1, _Payload
	b	_Start

	/* Fake Linux kernel header */
_StackBase0:
	.quad 0
_StackSize0:
	.quad 0
	.quad 0
	.quad 0
	.quad 0
	.quad 0
	.ascii "ARM\x64"
	.long 0
	.ascii "EDK2-MSM"

_StackBase:
	.quad UEFI_BASE
_StackSize:
	.quad UEFI_SIZE

/*
 * A57 boot stage log at 0xBFF80000 (lk2nd ramoops: 0xA0100000+511M-512K).
 * Read back from lk2nd fastboot with: oem ramoops raw / get_staged.
 * Offset 0 = magic "A57LOG01", offset 8 = last stage number.
 */
.macro A57_LOG value
	movz	x9, #0xBFF8, lsl #16
	movz	x13, #0x3541
	movk	x13, #0x4C37, lsl #16
	movk	x13, #0x474F, lsl #32
	movk	x13, #0x3130, lsl #48
	str	x13, [x9]
	movz	x14, #\value
	str	x14, [x9, #8]
	dc	civac, x9
.endm

_Start:
	A57_LOG 1

	/* visual checkpoint #1: light grey band (only if display scanning) */
	movz	x10, #0x9000, lsl #16
	movk	x10, #0x1000
	movz	x11, #0x9000, lsl #16
	movk	x11, #0x1010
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
	ldr	x6, _StackSize

_CopyLoop:
	ldp	x2, x3, [x4], #16
	stp	x2, x3, [x5], #16
	subs	x6, x6, #16
	b.ne	_CopyLoop
	ldr	x5, _StackBase

	A57_LOG 2

	/* visual checkpoint #2: dark grey band, small range */
	movz	x10, #0x9000, lsl #16
	movk	x10, #0x1010
	movz	x11, #0x9000, lsl #16
	movk	x11, #0x1020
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
	b	_Dead

.text
.align 4

_Payload:
	/* code follows */