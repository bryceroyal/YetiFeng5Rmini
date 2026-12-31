/* The BLE backend for tests/btweak_host.c: src/platform/jl_sdk/bt_le.c, switched on as if a phone could connect. */
#include <string.h>
#include "platform/jl_sdk/bt_le.c"

uint8_t __btram_data_start[4], __btram_data_end[4], __btram_data_load[4], __btram_bss_start[4], __btram_bss_end[4], __btram_heap_start[4], __btram_heap_end[4];
int config_btctler_le_roles, config_btctler_le_hw_nums, config_btctler_le_rx_nums;
char gRadioName[16] = "TEST";
int os_taskq_pend(const char *t, int *m, int n) { (void)t; (void)m; (void)n; return 0; }
void ll_hci_private_free_dma_rx(const uint8_t *p) { (void)p; }
uint8_t CALIB_Byte(uint16_t a) { (void)a; return 0; }
uint32_t FLASH_Read(uint32_t a, uint8_t *b, uint32_t n) { (void)a; memset(b, 0, n); return n; }
void __real_ccm_memory_v2(const uint8_t *key, const uint8_t *nonce, const uint8_t *aad, uint32_t aad_len, uint8_t *out, uint32_t len,
                          const uint8_t *in, uint8_t *mic, uint32_t mic_len, uint32_t decrypt)
{
	(void)key; (void)nonce; (void)aad; (void)aad_len; (void)out; (void)len; (void)in; (void)mic; (void)mic_len; (void)decrypt;
}

/* the rest of the controller: nothing */
__asm__(".text\n"
	".globl bt_max_pwr_set, bt_pll_para, btctrler_task_init, BTGLUE_QueueReset, BTGLUE_TimersReset, BTGLUE_TimersRun, dev_hci_set_event_mask\n"
	".globl FMGLUE_BtHeap, hci_controller_destory, hci_controller_init, hci_transport_h4_controller_instance\n"
	".globl le_controller_set_mac, le_controller_set_random_mac, ll_event_handler, ll_hci_adv_enable, ll_hci_adv_scan_response_set_data\n"
	".globl ll_hci_adv_set_data, ll_hci_adv_set_params, ll_hci_cmd_handler, ll_hci_disconnect, ll_hci_long_term_key_request_nagative_reply\n"
	".globl ll_hci_long_term_key_request_reply, ll_hci_scan_enable, ll_hci_scan_set_params, ll_hci_set_event_mask\n"
	"bt_max_pwr_set: bt_pll_para: btctrler_task_init: BTGLUE_QueueReset: BTGLUE_TimersReset: BTGLUE_TimersRun: dev_hci_set_event_mask:\n"
	"FMGLUE_BtHeap: hci_controller_destory: hci_controller_init: hci_transport_h4_controller_instance:\n"
	"le_controller_set_mac: le_controller_set_random_mac: ll_event_handler: ll_hci_adv_enable: ll_hci_adv_scan_response_set_data:\n"
	"ll_hci_adv_set_data: ll_hci_adv_set_params: ll_hci_cmd_handler: ll_hci_disconnect: ll_hci_long_term_key_request_nagative_reply:\n"
	"ll_hci_long_term_key_request_reply: ll_hci_scan_enable: ll_hci_scan_set_params: ll_hci_set_event_mask: ret\n");

void LE_Setup(void (*rx)(const uint8_t *, uint16_t))
{
	s_on = s_ser = 1;
	s_kind = 1;
	s_rx = rx;
}
