#include "board/felica-lookup.h"

bool sg_nfc_felica_lookup_supported(void)
{
    return false;
}

bool sg_nfc_felica_lookup_query(
    const char *idm_hex,
    const char *pmm_hex,
    char *access_code_out,
    size_t access_code_size)
{
    (void) idm_hex;
    (void) pmm_hex;

    if (access_code_out != NULL && access_code_size > 0) {
        access_code_out[0] = '\0';
    }

    return false;
}
