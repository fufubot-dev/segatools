#include <windows.h>

#include <assert.h>
#include <stdlib.h>

#include "board/aime-dll.h"

#include "util/dll-bind.h"
#include "util/dprintf.h"

const struct dll_bind_sym aime_dll_syms[] = {
    {
        .sym = "aime_io_init",
        .off = offsetof(struct aime_dll, init),
    }, {
        .sym = "aime_io_nfc_poll",
        .off = offsetof(struct aime_dll, nfc_poll),
    }, {
        .sym = "aime_io_nfc_get_aime_id",
        .off = offsetof(struct aime_dll, nfc_get_aime_id),
    }, {
        .sym = "aime_io_nfc_get_felica_id",
        .off = offsetof(struct aime_dll, nfc_get_felica_id),
    }, {
        .sym = "aime_io_led_set_color",
        .off = offsetof(struct aime_dll, led_set_color),
    }
};

const struct dll_bind_sym mifare_dll_syms[] = {
    {
        .sym = "aime_io_nfc_get_mifare_block",
        .off = offsetof(struct aime_dll, nfc_get_mifare_block),
    }
};

const struct dll_bind_sym felica_pmm_syms[] = {
    {
        .sym = "aime_io_nfc_get_felica_pmm",
        .off = offsetof(struct aime_dll, nfc_get_felica_pmm),
    }
};

const struct dll_bind_sym fw_version_syms[] = {
    {
        .sym = "aime_io_nfc_get_fw_version",
        .off = offsetof(struct aime_dll, nfc_get_fw_version),
    }
};

const struct dll_bind_sym hw_version_syms[] = {
    {
        .sym = "aime_io_nfc_get_hw_version",
        .off = offsetof(struct aime_dll, nfc_get_hw_version),
    }
};

const struct dll_bind_sym nfc_reset_syms[] = {
    {
        .sym = "aime_io_nfc_reset",
        .off = offsetof(struct aime_dll, nfc_reset),
    }
};

const struct dll_bind_sym vfd_syms[] = {
    {
        .sym = "aime_io_vfd_set_text",
        .off = offsetof(struct aime_dll, vfd_set_text),
    }, {
        .sym = "aime_io_vfd_set_state",
        .off = offsetof(struct aime_dll, vfd_set_state),
    }
};

struct aime_dll aime_dll;

// Copypasta DLL binding and diagnostic message boilerplate.
// Not much of this lends itself to being easily factored out. Also there
// will be a lot of API-specific branching code here eventually as new API
// versions get defined, so even though these functions all look the same
// now this won't remain the case forever.

HRESULT aime_dll_init(const struct aime_dll_config *cfg, HINSTANCE self)
{
    uint16_t (*get_api_version)(void);
    const struct dll_bind_sym *sym, *mifare_sym, *pmm_sym, *fw_version_sym,
            *hw_version_sym, *reset_sym, *vfd_sym;
    HINSTANCE owned;
    HINSTANCE src;
    HRESULT hr, hr1, hr2, hr3;

    if (aime_dll.init != NULL) {
        return S_OK;
    }

    assert(cfg != NULL);
    assert(self != NULL);

    owned = NULL;
    src = NULL;

    if (cfg->path[0] != L'\0') {
        owned = LoadLibraryW(cfg->path);

        if (owned == NULL) {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (GetLastError() == ERROR_BAD_EXE_FORMAT) {
                // Attempt load DLL thru aime2x proxy
                dprintf("NFC: Attempting to load IO DLL of different architecture through aime2x proxy.\n");
                owned = LoadLibraryW(L"aime2x.dll");
                if (owned == NULL) {
                    hr = HRESULT_FROM_WIN32(GetLastError());
                    dprintf("NFC: Failed to load aime2x DLL: %lx: %S\n",
                            hr, cfg->path);
                    goto end;
                }
            }
        }

        if (owned == NULL) {
            dprintf("NFC: Failed to load IO DLL: %lx: %S\n",
                    hr,
                    cfg->path);

            goto end;
        }

        dprintf("NFC: Using custom IO DLL: %S\n", cfg->path);
        src = owned;
    } else {
        src = self;
    }

    get_api_version = (void *) GetProcAddress(src, "aime_io_get_api_version");

    if (get_api_version != NULL) {
        aime_dll.api_version = get_api_version();
    } else {
        aime_dll.api_version = 0x0100;
        dprintf("NFC: Custom IO DLL does not expose aime_io_get_api_version, "
                "assuming API version 1.0.\n"
                "Please ask the developer to update their DLL.\n");
    }

    if (aime_dll.api_version >= 0x0200) {
        hr = E_NOTIMPL;
        dprintf("NFC: Custom IO DLL implements an unsupported "
                "API version (%#04x). Please update Segatools.\n",
                aime_dll.api_version);

        goto end;
    }

    sym = aime_dll_syms;
    hr = dll_bind(&aime_dll, src, &sym, _countof(aime_dll_syms));

    if (FAILED(hr)) {
        if (src != self) {
            dprintf("NFC: Custom IO DLL does not provide function "
                    "\"%s\". Please contact your IO DLL's developer for "
                    "further assistance.\n",
                    sym->sym);

            goto end;
        } else {
            dprintf("Internal error: could not reflect \"%s\"\n", sym->sym);
        }
    }

    if (aime_dll.api_version >= 0x0101) {
        mifare_sym = mifare_dll_syms;
        hr1 = dll_bind(&aime_dll, src, &mifare_sym, _countof(mifare_dll_syms));

        if (FAILED(hr1)) {
             aime_dll.nfc_get_mifare_block = NULL;
        }
    }

    if (aime_dll.api_version >= 0x0110) {
        reset_sym = nfc_reset_syms;
        hr1 = dll_bind(&aime_dll, src, &reset_sym, _countof(nfc_reset_syms));

        if (FAILED(hr1)) {
             aime_dll.nfc_reset = NULL;
        }
    }

    pmm_sym = felica_pmm_syms;
    hr2 = dll_bind(&aime_dll, src, &pmm_sym, _countof(felica_pmm_syms));

    if (FAILED(hr2)) {
        aime_dll.nfc_get_felica_pmm = NULL;
    }

    fw_version_sym = fw_version_syms;
    hr3 = dll_bind(&aime_dll, src, &fw_version_sym, _countof(fw_version_syms));

    if (FAILED(hr3)) {
        aime_dll.nfc_get_fw_version = NULL;
    }

    hw_version_sym = hw_version_syms;
    hr3 = dll_bind(&aime_dll, src, &hw_version_sym, _countof(hw_version_syms));

    if (FAILED(hr3)) {
        aime_dll.nfc_get_hw_version = NULL;
    }

    vfd_sym = vfd_syms;
    hr2 = dll_bind(&aime_dll, src, &vfd_sym, _countof(vfd_syms));

    if (FAILED(hr2)) {
        aime_dll.vfd_set_text = NULL;
        aime_dll.vfd_set_state = NULL;
    }


    owned = NULL;

end:
    if (owned != NULL) {
        FreeLibrary(owned);
    }

    return hr;
}
