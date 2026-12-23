/* SPDX-License-Identifier: GPL-3.0-or-later
 * RPL data exports are pointers to the allocator functions. */
.section .fimport_homebrew_memorymapping,"ax",@0x80000002
.balign 16
.long 1,0
.asciz "homebrew_memorymapping"
.balign 8
.section .dimport_homebrew_memorymapping,"a",@0x80000002
.balign 16
.long 1,0
.asciz "homebrew_memorymapping"
.balign 8
.macro mapped name
.global \name
.type \name,@object
\name:
.long 0,0
.endm
mapped MEMAllocFromMappedMemoryEx
mapped MEMFreeToMappedMemory
mapped MEMAllocFromMappedMemoryForGX2Ex

