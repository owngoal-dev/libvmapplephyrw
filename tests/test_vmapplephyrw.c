/* SPDX-License-Identifier: MIT */
#include <vmapplephyrw/vmapplephyrw.h>
#include <vmapplephyrw/vmapplephyrw_host.h>
#include "arch.h"
#include "cli_util.h"
#include "libkrw_plugin.h"

#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum mock_mode {
    MOCK_ON = 0,
    MOCK_OFF_UNSUPPORTED = 1,
    MOCK_OFF_SIGILL = 2,
};

static enum mock_mode g_mode = MOCK_ON;
static uint8_t g_ram[24];
static uint64_t g_sizes;
static uint64_t g_calls;

int64_t vmapplephyrw_host_call(uint64_t function, uint64_t pa, uint64_t size,
                               uint64_t value, uint64_t *out_value) {
    g_calls++;
    if (g_mode == MOCK_OFF_SIGILL) {
        raise(SIGILL);
        return VMAPPLEPHYRW_HOST_UNSUPPORTED;
    }
    if (g_mode == MOCK_OFF_UNSUPPORTED) {
        return VMAPPLEPHYRW_HOST_UNSUPPORTED;
    }
    if (function != VMAPPLEPHYRW_HOST_PHYS_READ && function != VMAPPLEPHYRW_HOST_PHYS_WRITE) {
        return VMAPPLEPHYRW_HOST_UNSUPPORTED;
    }
    if ((size != 1ULL && size != 2ULL && size != 4ULL && size != 8ULL) ||
        (pa & (size - 1ULL)) != 0ULL) {
        return VMAPPLEPHYRW_HOST_BAD_ACCESS;
    }
    if (pa < 0x9000ULL || pa - 0x9000ULL > sizeof(g_ram) ||
        size > sizeof(g_ram) - (pa - 0x9000ULL)) {
        return VMAPPLEPHYRW_HOST_NOTHING;
    }
    g_sizes = g_sizes * 10ULL + size;
    if (function == VMAPPLEPHYRW_HOST_PHYS_READ) {
        uint64_t v = 0;
        memcpy(&v, g_ram + (pa - 0x9000ULL), (size_t)size);
        /* Deliberately populate upper bits to ensure callers mask narrow reads. */
        if (size < 8ULL) {
            v |= (~0ULL << (size * 8ULL));
        }
        if (out_value) {
            *out_value = v;
        }
    } else {
        memcpy(g_ram + (pa - 0x9000ULL), &value, (size_t)size);
    }
    return VMAPPLEPHYRW_HOST_DONE;
}

static void test_probe_modes(void) {
    uint64_t v = 0;

    g_mode = MOCK_OFF_SIGILL;
    assert(vmapplephyrw_probe() == ENOTSUP);
    assert(pr64(0x9000ULL, &v) == ENOTSUP);
    assert(pw64(0x9000ULL, 0x1234ULL) == ENOTSUP);

    g_mode = MOCK_OFF_UNSUPPORTED;
    assert(vmapplephyrw_probe() == ENOTSUP);
    assert(pr64(0x9000ULL, &v) == ENOTSUP);

    g_mode = MOCK_ON;
    assert(vmapplephyrw_probe() == 0);
}

static void test_loads_and_stores(void) {
    g_mode = MOCK_ON;
    assert(vmapplephyrw_probe() == 0);
    memset(g_ram, 0, sizeof(g_ram));

    uint64_t v64 = 0;
    uint32_t v32 = 0;
    assert(pw64(0x9008ULL, 0x1122334455667788ULL) == 0);
    assert(pr64(0x9008ULL, &v64) == 0 && v64 == 0x1122334455667788ULL);

    assert(pw32(0x900cULL, 0xaabbccddU) == 0);
    assert(pr32(0x900cULL, &v32) == 0 && v32 == 0xaabbccddU);
    assert(pr64(0x9008ULL, &v64) == 0 && v64 == 0xaabbccdd55667788ULL);

    /* Narrow loads must zero-extend even if upper bits are non-zero. */
    assert(vmapplephyrw_phys_store(0x9000ULL, 1U, 0x5aULL) == 0);
    assert(vmapplephyrw_phys_load(0x9000ULL, 1U, &v64) == 0 && v64 == 0x5aULL);
    assert(vmapplephyrw_phys_store(0x9002ULL, 2U, 0xbeafULL) == 0);
    assert(vmapplephyrw_phys_load(0x9002ULL, 2U, &v64) == 0 && v64 == 0xbeafULL);

    /* Validation & fault mapping. */
    assert(pr64(0x9000ULL, NULL) == EINVAL);
    assert(pr32(0x9000ULL, NULL) == EINVAL);
    assert(vmapplephyrw_phys_load(0x9001ULL, 2U, &v64) == EINVAL);
    assert(vmapplephyrw_phys_load(0x9000ULL, 3U, &v64) == EINVAL);
    assert(vmapplephyrw_phys_store(0x9004ULL, 8U, 0ULL) == EINVAL);
    assert(vmapplephyrw_phys_store(0x9000ULL, 0U, 0ULL) == EINVAL);
    assert(pr64(0x8000ULL, &v64) == EFAULT);
    assert(pw64(0x9018ULL, 0ULL) == EFAULT);
}

static void test_any_length(void) {
    g_mode = MOCK_ON;
    assert(vmapplephyrw_probe() == 0);
    memset(g_ram, 0, sizeof(g_ram));

    uint8_t bytes[24], got[24];
    for (unsigned i = 0; i < 24; i++) {
        bytes[i] = (uint8_t)(i + 1);
    }

    g_sizes = 0;
    assert(vmapplephyrw_physwrite(0x9000ULL, bytes, 24, 0) == 0 && g_sizes == 888ULL);
    assert(memcmp(g_ram, bytes, 24) == 0);

    /* Unaligned write splits naturally and leaves neighboring bytes untouched. */
    g_sizes = 0;
    assert(vmapplephyrw_physwrite(0x9003ULL, "ABCDEFGHIJKLMNO", 15, 0) == 0 && g_sizes == 1482ULL);
    memcpy(bytes + 3, "ABCDEFGHIJKLMNO", 15);
    assert(memcmp(g_ram, bytes, 24) == 0);

    g_sizes = 0;
    assert(vmapplephyrw_physread(0x9001ULL, got, 7, 0) == 0 && g_sizes == 124ULL);
    assert(memcmp(got, bytes + 1, 7) == 0);

    /* Explicit granule enforces alignment and width strictly. */
    g_sizes = 0;
    assert(vmapplephyrw_physread(0x9004ULL, got, 12, 4) == 0 && g_sizes == 444ULL);
    assert(memcmp(got, bytes + 4, 12) == 0);
    assert(vmapplephyrw_physread(0x9002ULL, got, 4, 4) == EINVAL);
    assert(vmapplephyrw_physread(0x9000ULL, got, 8, 3) == EINVAL);
    assert(vmapplephyrw_physwrite(0x9000ULL, got, 6, 4) == EINVAL);
    assert(vmapplephyrw_physread(0x9000ULL, got, 16, 16) == EINVAL);
    assert(vmapplephyrw_physread(0x9000ULL, NULL, 4, 4) == EINVAL);
    assert(vmapplephyrw_physread(UINT64_MAX - 3ULL, got, 8, 0) == EFAULT);
    assert(vmapplephyrw_physread(0x9000ULL, NULL, 0, 0) == 0);
}

static void test_libkrw_plugin(void) {
    krw_handlers_t h;
    memset(&h, 0, sizeof(h));

    assert(kcall_initializer(NULL) == EINVAL);

    g_mode = MOCK_OFF_SIGILL;
    assert(kcall_initializer(&h) == ENOTSUP);
    assert(h.physread == NULL && h.physwrite == NULL);

    g_mode = MOCK_ON;
    assert(kcall_initializer(&h) == 0);
    assert(h.kcall != NULL && h.physread != NULL && h.physwrite != NULL);

    uint64_t ret = 0;
    assert(h.kcall(0x1234ULL, 0, NULL, &ret) == ENOTSUP);

    uint64_t in = 0xfeedfacecafebeefULL, out = 0;
    assert(h.physwrite(&in, 0x9008ULL, sizeof(in), 0) == EINVAL);
    assert(h.physread(0x9008ULL, &out, sizeof(out), 0) == EINVAL);
    assert(h.physwrite(&in, 0x9008ULL, sizeof(in), 8) == 0);
    assert(h.physread(0x9008ULL, &out, sizeof(out), 8) == 0 && out == in);
}

static void test_cli_parse(void) {
    uint64_t v = 0;
    assert(vmapplephyrw_parse_u64("0x800000000", &v) == 0 && v == 0x800000000ULL);
    assert(vmapplephyrw_parse_u64("42", &v) == 0 && v == 42ULL);
    assert(vmapplephyrw_parse_u64("-1", &v) != 0);
    assert(vmapplephyrw_parse_u64("", &v) != 0);
    assert(vmapplephyrw_parse_u64("0x1z", &v) != 0);
}

int main(void) {
    test_probe_modes();
    test_loads_and_stores();
    test_any_length();
    test_libkrw_plugin();
    test_cli_parse();
    printf("libvmapplephyrw C unit tests: ALL PASSED\n");
    return 0;
}
