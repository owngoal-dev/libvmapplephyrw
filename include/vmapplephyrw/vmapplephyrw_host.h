/* SPDX-License-Identifier: MIT */
#ifndef VMAPPLEPHYRW_HOST_H
#define VMAPPLEPHYRW_HOST_H

/*
 * Hypervisor ABI for physical memory read and write in an Apple-silicon iOS VM.
 *
 * Instruction: HVC #0 (0xd4000002), SMCCC vendor hypervisor service range.
 *
 *   in   X0  function ID: VMAPPLEPHYRW_HOST_PHYS_READ or _WRITE
 *        X1  physical address (IPA), aligned to X2
 *        X2  access width in bytes: 1, 2, 4 or 8
 *        X3  value to write (for _WRITE)
 *   out  X0  signed result code (sign-extended to 64 bits)
 *        X1  value read, zero-extended from X2 bytes (only when _READ returns DONE)
 *
 * Entry paths:
 *   - EL0 (userspace): HVC #0 traps as an undefined instruction to EL1. When
 *     enabled, the hypervisor intercepts HVC #0 with one of the function IDs
 *     below in X0 in its user-undef hook, performs the physical access, writes
 *     the saved X0/X1, advances saved PC by 4, and returns via the kernel's
 *     saved-state signing path. When disabled, or when X0 is another value,
 *     the exception continues to normal triage (SIGILL).
 *   - EL1 (kernel): HVC #0 traps directly to EL2 with the same register ABI.
 *     When disabled, returns VMAPPLEPHYRW_HOST_UNSUPPORTED (-1).
 *
 * Probe convention:
 *   Calling VMAPPLEPHYRW_HOST_PHYS_READ with X1=0, X2=0 performs no memory or
 *   MMIO access and returns VMAPPLEPHYRW_HOST_BAD_ACCESS (-3) when enabled, or
 *   raises SIGILL (EL0) / returns -1 (EL1) when disabled.
 *
 * Semantics:
 *   One access of width X2 to RAM or an MMIO device register, bypassing guest
 *   stage-1 page tables, PPL, SPTM and KTRR. On RAM writes, the host updates
 *   its shadow page-table copies and invalidates instruction caches; guest
 *   TLBs keep old translations until invalidated by the guest.
 */
#define VMAPPLEPHYRW_HOST_PHYS_READ  0xC6004B00ULL
#define VMAPPLEPHYRW_HOST_PHYS_WRITE 0xC6004B01ULL

#define VMAPPLEPHYRW_HOST_DONE        0
#define VMAPPLEPHYRW_HOST_UNSUPPORTED (-1)
#define VMAPPLEPHYRW_HOST_BAD_ACCESS  (-3) /* size or alignment */
#define VMAPPLEPHYRW_HOST_NOTHING     (-4) /* nothing is there, or it cannot be written */

#endif /* VMAPPLEPHYRW_HOST_H */
