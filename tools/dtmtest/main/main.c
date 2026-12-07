// Radio-level (DTM) test between two C3 boards, no advertising or scanning involved. DTM_ROLE=tx or rx at build time.
// TX sends test packets on channels 0, 19, 39 (2402, 2440, 2480 MHz), 2 s each; RX listens 1 s per channel and prints how many it got.
#include <stdio.h>
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"

static const uint8_t chans[3] = { 0, 19, 39 };
static struct ble_gap_event_listener s_lis;
static volatile int s_cnt = -1;

static int on_evt(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    if (ev->type == BLE_GAP_EVENT_TEST_UPDATE && ev->dtm_state.update_evt == BLE_GAP_DTM_END_EVT) s_cnt = ev->dtm_state.num_pkt;
    return 0;
}

static void run(void *p)
{
    (void)p;
    ble_gap_event_listener_register(&s_lis, on_evt, NULL);
    for (int round = 0;; round++) {
        for (int i = 0; i < 3; i++) {
            int c = chans[i], rc;
#ifdef DTM_TX
            rc = ble_gap_dtm_tx_start(c, 37, 0);
            vTaskDelay(pdMS_TO_TICKS(2000));
            ble_gap_dtm_stop();
            printf("DTM tx ch=%d (%d MHz) start rc=%d\n", c, 2402 + 2 * c, rc);
#else
            s_cnt = -1;
            rc = ble_gap_dtm_rx_start(c);
            vTaskDelay(pdMS_TO_TICKS(1000));
            ble_gap_dtm_stop();
            vTaskDelay(pdMS_TO_TICKS(100));
            printf("DTM rx ch=%d (%d MHz) rc=%d packets=%d\n", c, 2402 + 2 * c, rc, s_cnt);
#endif
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
}

static void on_sync(void) { xTaskCreate(run, "dtm", 4096, NULL, 5, NULL); }
static void host_task(void *p) { (void)p; nimble_port_run(); nimble_port_freertos_deinit(); }

void app_main(void)
{
    nvs_flash_init();
    nimble_port_init();
    ble_hs_cfg.sync_cb = on_sync;
    nimble_port_freertos_init(host_task);
}
