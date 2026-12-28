# SPDX-License-Identifier: MIT
#
# Wii / vWii channel boot stub.
#
# A real Wii and a vWii start a Wii Menu channel's boot program (content 1)
# differently:
#   - A Wii starts the CPU at physical 0x3400 with address translation off,
#     whatever the DOL's entry field says: `_start` below.
#   - A vWii (the Wii U's BC-NAND) loads the program and jumps to the DOL's
#     entry field with translation on: `vwii_entry` below.
#
# Both set the CPU and memory up the way the Homebrew Channel leaves them
# for a program (caches, BATs, segments, HID4, no BI2) and then jump to the
# application's libogc entry (0x80003f00, passed as `channel_entry`) with
# translation on. Without this, a channel launched from the Wii Menu hangs
# on real hardware (the DOL entry alone is only good for HBC/Dolphin).
#
# tools/elf2dol.py places this at 0x80003400 as the DOL's first text section
# and sets the DOL entry field to `vwii_entry` (0x80003408).

	.text
	.globl	_start
_start:				# 0x80003400, real mode (a Wii)
	b	setup
	.long	0x52465457		# "RFTW": elf2dol.py checks this is the stub

	.globl	vwii_entry
vwii_entry:			# 0x80003408, translation on (a vWii): the DOL entry
	li	3, 0
	mtsrr1	3			# into setup with interrupts and translation off
	lis	3, setup@h
	ori	3, 3, setup@l
	clrlwi	3, 3, 2			# its physical address
	mtsrr0	3
	rfi

setup:
	# Caches off and invalidated, then on (the branch caches too)
	lis	3, 0x0011
	ori	3, 3, 0x0c64
	mtspr	1008, 3
	isync
	li	4, 0x2000		# MSR: floating point on, translation off
	mtmsr	4
	isync
	ori	3, 3, 0xc000
	mtspr	1008, 3
	isync

	# Empty the L2 cache without writing anything back (the launch leaves
	# the previous program's lines in it and libogc 3.1.0 turns the L2 back
	# on without invalidating it). Not on a Wii U's CPU (Espresso, PVR
	# 0x7001xxxx): a vWii never started a channel with this clear.
	mfpvr	3
	srwi	3, 3, 16
	cmplwi	3, 0x7001
	beq	9f
	mfspr	3, 1011
	rlwinm	3, 3, 0, 12, 10		# HID4 without L2CFI (bit 11)
	mtspr	1011, 3
	isync
	sync
	li	3, 0
	mtspr	1017, 3			# L2 off
	sync
	lis	3, 0x0020		# L2I: global invalidate
	mtspr	1017, 3
1:	mfspr	3, 1017
	andi.	3, 3, 1			# L2IP: still invalidating
	bne	1b
	li	3, 0
	mtspr	1017, 3			# L2I off again; libogc turns the L2 on
	sync
9:

	# No BATs, then every segment invalid
	li	0, 0
	mtspr	528, 0
	mtspr	530, 0
	mtspr	532, 0
	mtspr	534, 0
	mtspr	536, 0
	mtspr	538, 0
	mtspr	540, 0
	mtspr	542, 0
	mtspr	560, 0
	mtspr	562, 0
	mtspr	564, 0
	mtspr	566, 0
	mtspr	568, 0
	mtspr	570, 0
	mtspr	572, 0
	mtspr	574, 0
	isync
	lis	0, 0x8000
	mtsr	0, 0
	mtsr	1, 0
	mtsr	2, 0
	mtsr	3, 0
	mtsr	4, 0
	mtsr	5, 0
	mtsr	6, 0
	mtsr	7, 0
	mtsr	8, 0
	mtsr	9, 0
	mtsr	10, 0
	mtsr	11, 0
	mtsr	12, 0
	mtsr	13, 0
	mtsr	14, 0
	mtsr	15, 0
	isync

	# BAT0: 0x80000000 = MEM1 (256 MB block), cached, code and data
	li	3, 0x0002
	lis	4, 0x8000
	ori	4, 4, 0x1fff
	mtspr	529, 3			# IBAT0L
	mtspr	528, 4			# IBAT0U
	mtspr	537, 3			# DBAT0L
	mtspr	536, 4			# DBAT0U
	isync
	# BAT4: 0x90000000 = MEM2, cached, code and data
	addis	3, 3, 0x1000
	addis	4, 4, 0x1000
	mtspr	561, 3			# IBAT4L
	mtspr	560, 4			# IBAT4U
	mtspr	569, 3			# DBAT4L
	mtspr	568, 4			# DBAT4U
	isync
	# DBAT1: 0xc0000000 = MEM1 and the registers, uncached
	li	3, 0x002a
	lis	4, 0xc000
	ori	4, 4, 0x1fff
	mtspr	539, 3			# DBAT1L
	mtspr	538, 4			# DBAT1U
	isync
	# DBAT5: 0xd0000000 = MEM2, uncached
	addis	3, 3, 0x1000
	addis	4, 4, 0x1000
	mtspr	571, 3			# DBAT5L
	mtspr	570, 4			# DBAT5U
	isync
	# BATs 4 to 7 on
	lis	3, 0x8200
	mtspr	1011, 3
	isync

	# Nothing was booted from a disc: no BI2
	li	0, 0
	stw	0, 0xf4(0)

	# To the application's libogc entry (0x80003f00), translation on
	lis	3, channel_entry@h
	ori	3, 3, channel_entry@l
	mtsrr0	3
	mfmsr	3
	ori	3, 3, 0x30
	mtsrr1	3
	rfi
