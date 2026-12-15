// Chuniio JVS Compatibility Layer for Chusan
// This file will present to chuniio as the old JVS-based chunithm, so that
// all chuniio functionalities can stay in the 32-bit game process. JVS switches
// which are now io4-based will be forwarded to the amdaemon hook via shared
// memory IPC and read back by the game through amdipc. We pay a negligible
// efficiency drop to prevent issues from running two copies of chuniio, such
// as exclusive usb device access

#include <stdbool.h>
#include <stdint.h>

struct io4_state;

#ifdef __cplusplus
extern "C" {
#endif

HRESULT chusan_jvsio_init(void);

bool chusan_jvsio_is_active(void);
bool chusan_jvsio_ipc_is_connected(void);
const volatile struct io4_state *chusan_jvsio_get_ipc_state(void);
uint8_t chusan_jvsio_get_beams(void);
void chusan_jvsio_pulse_test(void);
void chusan_jvsio_pulse_service(void);
void chusan_jvsio_add_coin(void);

#ifdef __cplusplus
}
#endif
