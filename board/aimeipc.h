#pragma once

#include <windows.h>
#include <stdint.h>

#define AIME_SHM_NAME "amdipc_shm_aime2x"

typedef enum aime_rpc_cmd {
	AIME_NOP = 0,
	AIME_GET_VERSION,
	AIME_INIT,
	AIME_NFC_POLL,
	AIME_NFC_GET_AIME_ID,
	AIME_NFC_GET_MIFARE_BLOCK,
	AIME_NFC_GET_FELICA_ID,
	AIME_NFC_GET_FELICA_PMM,
	AIME_NFC_GET_FW_VERSION,
	AIME_NFC_GET_HW_VERSION,
	AIME_NFC_RESET,
	AIME_LED_SET_COLOR
} aime_rpc_cmd_t;


typedef enum aime_rpc_state {
	AIME_STATE_INVALID = 0,
	AIME_STATE_START,
	AIME_STATE_OPEN,
	AIME_STATE_CLOSE,
	AIME_STATE_ERROR
} aime_rpc_state_t;

// Caution: structs are used for IPC between different architectures (ia32 and
// amd64) Using types without explicit sizes (e.g. size_t) will break coherence
#pragma pack(push, 1)

typedef struct aime_ipc_get_version {
	uint16_t version;
} aime_ipc_get_version_t;

typedef struct aime_ipc_init {
	uint32_t ret;
} aime_ipc_init_t;

typedef struct aime_ipc_nfc_poll {
	uint32_t ret;
	uint8_t unit_no;
} aime_ipc_nfc_poll_t;

typedef struct aime_ipc_get_aime_id {
	uint32_t ret;
	uint32_t luid_size;
	uint8_t unit_no;
	uint8_t luid[16];
} aime_ipc_get_aime_id_t;

typedef struct aime_ipc_get_mifare_block {
	uint32_t ret;
	uint32_t block_size;
	uint8_t unit_no;
	uint8_t block[32];
} aime_ipc_get_mifare_block_t;

typedef struct aime_ipc_get_felica_id {
	uint32_t ret;
	uint64_t IDm;
	uint8_t unit_no;
} aime_ipc_get_felica_id_t;

typedef struct aime_ipc_get_felica_pmm {
	uint32_t ret;
	uint64_t PMm;
	uint8_t unit_no;
} aime_ipc_get_felica_pmm_t;

typedef struct aime_ipc_get_fw_version {
	uint32_t ret;
	uint32_t version_size;
	uint8_t unit_no;
	uint8_t version[16];
} aime_ipc_get_fw_version_t;

typedef struct aime_ipc_get_hw_version {
	uint32_t ret;
	uint32_t version_size;
	uint8_t unit_no;
	char version[16];
} aime_ipc_get_hw_version_t;

typedef struct aime_ipc_nfc_reset {
	uint32_t ret;
	uint8_t unit_no;
} aime_ipc_nfc_reset_t;


typedef struct aime_ipc_led_set_color {
	uint8_t unit_no;
	uint8_t r, g, b;
} aime_ipc_led_set_color_t;

typedef struct aime_ipcdata {
	union {
		struct {
			uint8_t state;
			uint8_t req, resp;
		};
		uint32_t header;
	};
	union {
		aime_ipc_get_version_t get_version;
		aime_ipc_init_t init;
		aime_ipc_nfc_poll_t nfc_poll;
		aime_ipc_get_aime_id_t get_aime_id;
		aime_ipc_get_mifare_block_t get_mifare_block;
		aime_ipc_get_felica_id_t get_felica_id;
		aime_ipc_get_felica_pmm_t get_felica_pmm;
		aime_ipc_get_fw_version_t get_fw_version;
		aime_ipc_get_hw_version_t get_hw_version;
		aime_ipc_nfc_reset_t nfc_reset;
		aime_ipc_led_set_color_t led_set_color;
	};
	wchar_t path[MAX_PATH];
} aime_ipcdata_t;

#pragma pack(pop)
