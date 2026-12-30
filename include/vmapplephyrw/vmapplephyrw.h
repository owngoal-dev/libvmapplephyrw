/* SPDX-License-Identifier: MIT */
#ifndef VMAPPLEPHYRW_H
#define VMAPPLEPHYRW_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Check whether the virtual machine exposes the physical memory interface.
 * Performs a zero-size probe call with SIGILL protection so calling this on
 * real hardware or in a VM with physical access disabled returns ENOTSUP
 * instead of terminating the process.
 *
 * Returns 0 if available, ENOTSUP if unavailable.
 */
int vmapplephyrw_probe(void);

/*
 * One aligned access of 1, 2, 4 or 8 bytes to a physical address (RAM or MMIO
 * device register). Bypasses guest page tables, PPL, SPTM and KTRR.
 *
 * Errors:
 *   ENOTSUP  virtual machine does not offer physical memory
 *   EINVAL   invalid pointer, size not in {1, 2, 4, 8}, or unaligned pa
 *   EFAULT   nothing responds at pa, or the region cannot be written (e.g. ROM)
 */
int vmapplephyrw_phys_load(uint64_t pa, uint32_t size, uint64_t *out_value);
int vmapplephyrw_phys_store(uint64_t pa, uint32_t size, uint64_t value);

int pr64(uint64_t pa, uint64_t *out_value);
int pw64(uint64_t pa, uint64_t value);
int pr32(uint64_t pa, uint32_t *out_value);
int pw32(uint64_t pa, uint32_t value);

/*
 * Transfer any length in accesses of `granule` bytes (1, 2, 4 or 8), to which
 * both `pa` and `len` must be aligned. With `granule == 0`, any alignment and
 * length are split into the largest aligned accesses that fit (RAM only; pass
 * an explicit granule for MMIO registers).
 */
int vmapplephyrw_physread(uint64_t pa, void *buf, size_t len, uint32_t granule);
int vmapplephyrw_physwrite(uint64_t pa, const void *buf, size_t len, uint32_t granule);

#ifdef __cplusplus
}
#endif

#endif /* VMAPPLEPHYRW_H */
