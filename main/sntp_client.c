#include "esp_event.h"
#include "esp_log.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <time.h>

static const char *TAG = "TIME";

static int64_t sntp_offset_us;
static int64_t init_time;

extern inline void log_csv(const char *etype_str, char touch, int64_t evt_ts, const char *task, int64_t start_us, int64_t end_us,
                           BaseType_t *xHigherPriorityTaskWoken);
static void time_sync_notification_cb(struct timeval *tv) { ESP_LOGI(TAG, "Tempo sincronizado via SNTP."); }

void sntp_init_config() {
    // Define fuso (Brasil sem DST): BRT-3
    setenv("TZ", "BRT+3", 1);
    tzset();

    // SNTP
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_set_time_sync_notification_cb(time_sync_notification_cb);
    sntp_setservername(0, "a.st1.ntp.br");
    sntp_setservername(1, "b.st1.ntp.br");
    sntp_setservername(2, "pool.ntp.org");
    sntp_init();

    // Aguarda 1ª sincronização (até 15 s)
    for (int i = 0; i < 30 && sntp_get_sync_status() == SNTP_SYNC_STATUS_RESET; ++i) {
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    time_t now = 0;
    struct tm timeinfo = {0};

    time(&now);
    int64_t local_us = esp_timer_get_time();
    sntp_offset_us = ((int64_t)now * 1000000) - local_us;
    localtime_r(&now, &timeinfo);
    if (timeinfo.tm_year < (2016 - 1900)) {
        ESP_LOGW(TAG, "Ainda sem sync. Verifique WiFi/NTP.");
    } else {
        char buf[64];
        strftime(buf, sizeof(buf), "%d/%m/%Y %H:%M:%S %Z", &timeinfo);
        ESP_LOGI(TAG, "Hora atual: %s", buf);
    }
}

void vTaskSyncTime() {
    TickType_t xLastWakeTime;
    xLastWakeTime = xTaskGetTickCount();
    TickType_t lastUpdateTick = xLastWakeTime;
    while (1) {
        int64_t t_start = esp_timer_get_time();

        time_t now;
        time(&now);
        int64_t local_us = esp_timer_get_time();
        sntp_offset_us = ((int64_t)now * 1000000LL) - local_us;

        TickType_t nowTick = xTaskGetTickCount();
        TickType_t ticksSinceLastUpdate = nowTick - lastUpdateTick;
        lastUpdateTick = nowTick;

        ESP_LOGI(TAG, "Ticks since last update: %lu", (unsigned long)ticksSinceLastUpdate);

        int64_t t_end = esp_timer_get_time();
        log_csv("TASK", 0, t_start + sntp_offset_us, "TIME_TASK", t_start, t_end, NULL);
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
    }
}

void initialize_time() { init_time = esp_timer_get_time(); }
time_t get_time_offset() { return sntp_offset_us; }