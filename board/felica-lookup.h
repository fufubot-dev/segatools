#pragma once

#include <stdbool.h>
#include <stddef.h>

/*
 * Optional FeliCa IDm -> Access Code lookup extension hook.
 *
 * Open-source builds compile board/felica-lookup-stub.c, which reports
 * unsupported and performs no network requests.
 */
bool sg_nfc_felica_lookup_supported(void);

bool sg_nfc_felica_lookup_query(
    const char *idm_hex,
    const char *pmm_hex,
    char *access_code_out,
    size_t access_code_size);
