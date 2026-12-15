#include <windows.h>

#include <process.h>

#include "util/dprintf.h"
#include "util/ipc.h"
#include "board/aime-dll.h"
#include "board/aime-proxy.h"
#include "board/aimeipc.h"

static volatile aime_ipcdata_t *ipcdata;

static struct aime_dll_param
{
	struct aime_dll_config cfg;
	HINSTANCE self;
} aimeio_params;

static unsigned int __stdcall aime_proxy_thread_proc(void *ctx);

static bool aime_proxy_is_mux_path(const wchar_t *path)
{
	const wchar_t *name;

	name = wcsrchr(path, L'\\');

	if (name == NULL) {
		name = wcsrchr(path, L'/');
	}

	name = name != NULL ? name + 1 : path;

	return _wcsicmp(name, L"aimeio-mux.dll") == 0;
}

HRESULT aime_proxy_init(const struct aime_dll_config *cfg, HINSTANCE self)
{
	if (cfg->path[0] != L'\0')
	{
		ipcdata = ipc_open_mapping(sizeof(aime_ipcdata_t), AIME_SHM_NAME);
		if (!ipcdata)
		{
			dprintf("NFC: aime2x proxy cannot open IPC shm\n");
			return E_FAIL;
		}

		aimeio_params.cfg = *cfg;

		aimeio_params.self = self;
		// Start polling thread
		_beginthreadex(
			NULL,
			0,
			aime_proxy_thread_proc,
			NULL,
			0,
			NULL);
	}
	return S_OK;
}

static HRESULT aime_proxy_load_dll()
{
	struct aime_dll_config cfg;
	HRESULT hr;
	int tries;

	cfg = aimeio_params.cfg;

	if (aime_proxy_is_mux_path(cfg.path)) {
		for (tries = 0; tries < 500 && ipcdata->path[0] == L'\0'; tries++) {
			Sleep(10);
		}
	}

	if (ipcdata->path[0] != L'\0') {
		wcsncpy_s(
				cfg.path,
				_countof(cfg.path),
				(const wchar_t *) ipcdata->path,
				_TRUNCATE);
		dprintf("NFC: aime2x proxy loading requested path: %S\n", cfg.path);
	} else if (aime_proxy_is_mux_path(cfg.path)) {
		dprintf(
				"NFC: aime2x proxy did not receive an aimeio-mux child path; "
				"refusing to load mux recursively\n");
		return E_FAIL;
	}

	hr = aime_dll_init(&cfg, aimeio_params.self);
	if (FAILED(hr))
	{
		return hr;
	}
	return S_OK;
}

static unsigned int __stdcall aime_proxy_thread_proc(void *ctx)
{
	while (ipcdata->state != AIME_STATE_START)
	{
		Sleep(1);
	}
	// Aime2x proxy service requested. Load DLL
	dprintf("NFC: aime2x proxy forwarding aimeio\n");
	HRESULT hr;
	hr = aime_proxy_load_dll();
	if (FAILED(hr))
	{
		dprintf("NFC: aime2x proxy failed to load DLL into provider: %lx\n", hr);
		ipcdata->init.ret = hr;
		ipcdata->state = AIME_STATE_ERROR;
		ipc_close_mapping(ipcdata);
		return 1;
	}
	ipcdata->state = AIME_STATE_OPEN;

	while (ipcdata->state == AIME_STATE_OPEN)
	{
		aime_rpc_cmd_t cmd = ipcdata->req;
		switch (cmd)
		{
		case AIME_GET_VERSION:
			ipcdata->get_version.version = aime_dll.api_version;
			break;
		case AIME_INIT:
			ipcdata->init.ret = aime_dll.init();
			break;
		case AIME_NFC_POLL:
			hr = aime_dll.nfc_poll(ipcdata->nfc_poll.unit_no);
			ipcdata->nfc_poll.ret = hr;
			break;
		case AIME_NFC_GET_AIME_ID:
			hr = aime_dll.nfc_get_aime_id(ipcdata->get_aime_id.unit_no,
										  (uint8_t *)ipcdata->get_aime_id.luid,
										  ipcdata->get_aime_id.luid_size);
			ipcdata->get_aime_id.ret = hr;
			break;
		case AIME_NFC_GET_MIFARE_BLOCK:
			if (aime_dll.nfc_get_mifare_block != NULL)
			{
				hr = aime_dll.nfc_get_mifare_block(
					ipcdata->get_mifare_block.unit_no,
					(uint8_t *)ipcdata->get_mifare_block.block,
					ipcdata->get_mifare_block.block_size);
				ipcdata->get_mifare_block.ret = hr;
			}
			else
			{
				ipcdata->get_mifare_block.ret = S_FALSE;
			}
			break;
		case AIME_NFC_GET_FELICA_ID:
			hr = aime_dll.nfc_get_felica_id(ipcdata->get_felica_id.unit_no,
											(uint64_t *)&ipcdata->get_felica_id.IDm);
			ipcdata->get_felica_id.ret = hr;
			break;
		case AIME_NFC_GET_FELICA_PMM:
			if (aime_dll.nfc_get_felica_pmm != NULL)
			{
				hr = aime_dll.nfc_get_felica_pmm(ipcdata->get_felica_pmm.unit_no,
												(uint64_t *)&ipcdata->get_felica_pmm.PMm);
				ipcdata->get_felica_pmm.ret = hr;
			}
			else
			{
				ipcdata->get_felica_pmm.ret = S_FALSE;
			}
			break;
		case AIME_NFC_GET_FW_VERSION:
			if (aime_dll.nfc_get_fw_version != NULL)
			{
				hr = aime_dll.nfc_get_fw_version(
					ipcdata->get_fw_version.unit_no,
					(uint8_t *) ipcdata->get_fw_version.version,
					ipcdata->get_fw_version.version_size);
				ipcdata->get_fw_version.ret = hr;
			}
			else
			{
				ipcdata->get_fw_version.ret = S_FALSE;
			}
			break;
		case AIME_NFC_GET_HW_VERSION:
			if (aime_dll.nfc_get_hw_version != NULL)
			{
				hr = aime_dll.nfc_get_hw_version(
					ipcdata->get_hw_version.unit_no,
					(char *) ipcdata->get_hw_version.version,
					ipcdata->get_hw_version.version_size);
				ipcdata->get_hw_version.ret = hr;
			}
			else
			{
				ipcdata->get_hw_version.ret = S_FALSE;
			}
			break;
		case AIME_LED_SET_COLOR:
			aime_dll.led_set_color(ipcdata->led_set_color.unit_no,
								   ipcdata->led_set_color.r,
								   ipcdata->led_set_color.g,
								   ipcdata->led_set_color.b);
			break;
		case AIME_NFC_RESET:
			if (aime_dll.nfc_reset != NULL)
			{
				hr = aime_dll.nfc_reset(ipcdata->nfc_reset.unit_no);
				ipcdata->nfc_reset.ret = hr;
			}
			else
			{
				ipcdata->nfc_reset.ret = S_OK;
			}
			break;
		case AIME_NOP:
			break;
		default:
			dprintf("NFC: aime2x proxy received unknown command %02X\n", cmd);
		}
		if (cmd != AIME_NOP)
		{
			ipcdata->req = AIME_NOP;
			ipcdata->resp = cmd;
		}
		else
		{
			Sleep(1);
		}
	}
	dprintf("NFC: aime2x proxy shutting down\n");
	ipc_close_mapping(ipcdata);
	return 0;
}
