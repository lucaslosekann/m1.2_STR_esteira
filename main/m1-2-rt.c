// Esteira Industrial (ESP32 + FreeRTOS) — 4 tasks com touch ISR
// - ENC_SENSE (periódica 5 ms) -> notifica SPD_CTRL
// - SPD_CTRL (hard RT) -> controle PI simulado, trata HMI (soft) se solicitado
// - SORT_ACT (hard RT, evento Touch B) -> aciona "desviador"
// - SAFETY_TASK (hard RT, evento Touch D) -> E-stop
// Compilado com ESP-IDF 5.x

#include "driver/gpio.h"
#include "driver/touch_pad.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos_config_cases.h"
#include "nvs_flash.h"
#include "sntp_client.h"
#include "soc/rtc_periph.h"
#include "soc/sens_periph.h"
#include "structs.h"
#include "tcp_client.h"
#include "udp_client.h"
#include "wifi.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define TAG "ESTEIRA"

// #define TCP
#define LED_GPIO 2

#define TOUCH_THRESH_NO_USE (0)
#define TOUCHPAD_FILTER_TOUCH_PERIOD (10)

// ====== Mapeamento dos touch pads ======
#define TP_OBJ TOUCH_PAD_NUM6   // Touch B -> detecção de objeto (desvio)
#define TP_HMI TOUCH_PAD_NUM4   // Touch C -> HMI/telemetria
#define TP_ESTOP TOUCH_PAD_NUM5 // Touch D -> E-stop
#define TP_LOAD TOUCH_PAD_NUM7  // Touch A -> Injeção de carga

// ====== Periodicidade, prioridades, stack ======

#define ENC_T_MS 5

#ifdef POLICY_RM
#define PRIO_ENC 4
#define PRIO_CTRL 5
#define PRIO_SORT 3
#define PRIO_ESTOP 5

#elif defined(POLICY_DM)

#define PRIO_ENC 5
#define PRIO_CTRL 4
#define PRIO_SORT 4
#define PRIO_ESTOP 5

#elif defined(POLICY_CUSTOM)

#define PRIO_ENC 3
#define PRIO_CTRL 4
#define PRIO_SORT 2
#define PRIO_ESTOP 5

#endif

#define PRIO_LOAD 0

#define STK 3072

// ====== Handles/IPC ======
static TaskHandle_t hENC = NULL, hCTRL = NULL, hSORT = NULL, hSAFE = NULL, hLOAD = NULL;

// Fila de eventos para o SORT_ACT
QueueHandle_t qSort = NULL;
QueueHandle_t qEStop = NULL;

// Semáforos para E-stop e HMI
static SemaphoreHandle_t semHMI = NULL;
static SemaphoreHandle_t semLoad = NULL;

// Estado "simulado" da esteira
typedef struct {
    float rpm;
    float pos_mm;
    float set_rpm;
} belt_state_t;

static belt_state_t g_belt = {.rpm = 0.f, .pos_mm = 0.f, .set_rpm = 120.0f};

static QueueHandle_t qLog = NULL;

static void apply_cpu_config(void) {
    esp_pm_config_t pm_config = {.max_freq_mhz = CONFIG_CPU_FREQ, .min_freq_mhz = CONFIG_CPU_FREQ, .light_sleep_enable = false};
    ESP_ERROR_CHECK(esp_pm_configure(&pm_config));
}

// ====== Logger CSV ======
static void task_logger(void *arg) {
    log_msg_t msg;
    for (;;) {
        if (xQueueReceive(qLog, &msg, portMAX_DELAY) == pdTRUE) {
            msg.now_us = esp_timer_get_time() + get_time_offset();
            tcp_transmit(msg);
            msg.now_us = esp_timer_get_time() + get_time_offset();
            udp_transmit(msg);
        }
    }
}

inline void log_csv(const char *etype_str, char touch, int64_t evt_ts, const char *task, int64_t start_us, int64_t end_us,
                    BaseType_t *xHigherPriorityTaskWoken) {
    static int32_t seq = 0;
    log_msg_t m = {0};
    m.seq = seq++;
    m.etype = (etype_str[0] == 'I') ? 'I' : 'T';
    m.touch = touch;
    m.evt_ts_us = evt_ts;
    strncpy(m.task_name, task ? task : "NONE", sizeof(m.task_name) - 1);
    m.start_us = start_us + get_time_offset();
    m.end_us = end_us + get_time_offset();
    // tentativa não bloqueante (em ISR use xQueueSendFromISR)
    if (xHigherPriorityTaskWoken != NULL) {
        xQueueSendFromISR(qLog, &m, xHigherPriorityTaskWoken);
    } else {
        xQueueSend(qLog, &m, 0);
    }
}

// ====== Util: busy loop previsível (~WCET) ======
static inline void cpu_tight_loop_us(uint32_t us) {
    int64_t start = esp_timer_get_time();
    while ((esp_timer_get_time() - start) < us) {
        __asm__ __volatile__("nop");
    }
}

// ====== ENC_SENSE (periódica 5 ms): estima velocidade/posição ======
static void enc_timer_cb(void *arg) {
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    vTaskNotifyGiveFromISR(hENC, &xHigherPriorityTaskWoken);
    if (xHigherPriorityTaskWoken) portYIELD_FROM_ISR();
}

static void task_enc_sense(void *arg) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        int64_t t_start = esp_timer_get_time();

        float err = g_belt.set_rpm - g_belt.rpm;
        g_belt.rpm += 0.05f * err;
        g_belt.pos_mm += (g_belt.rpm / 60.0f) * (ENC_T_MS / 1000.0f) * 100.0f;

        cpu_tight_loop_us(700);

        if (hCTRL) xTaskNotifyGive(hCTRL);

        int64_t t_end = esp_timer_get_time();
        log_csv("TASK", 0, 0, "ENC_SENSE", t_start, t_end, NULL);
    }
}

// ====== SPD_CTRL (encadeada) ======
static void task_spd_ctrl(void *arg) {
    float kp = 0.4f, ki = 0.1f, integ = 0.f;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        int64_t t_start = esp_timer_get_time();

        float err = g_belt.set_rpm - g_belt.rpm;
        integ += err * (ENC_T_MS / 1000.0f);
        float u = kp * err + ki * integ;
        g_belt.set_rpm += 0.1f * u;

        cpu_tight_loop_us(1200);

        if (xSemaphoreTake(semHMI, 0) == pdTRUE) {
            cpu_tight_loop_us(400);
        }

        int64_t t_end = esp_timer_get_time();
        log_csv("TASK", 0, 0, "SPD_CTRL", t_start, t_end, NULL);
    }
}

// ====== SORT_ACT (evento Touch B) ======
static void task_sort_act(void *arg) {
    sort_evt_t ev;
    for (;;) {
        if (xQueueReceive(qSort, &ev, portMAX_DELAY) == pdTRUE) {
            int64_t t_start = esp_timer_get_time();

            cpu_tight_loop_us(700);

            int64_t t_end = esp_timer_get_time();
            log_csv("TASK", 0, ev.t_evt_us, "SORT_ACT", t_start, t_end, NULL);
        }
    }
}

// ====== SAFETY_TASK (evento Touch D) ======
static void task_safety(void *arg) {
    sort_evt_t ev;
    for (;;) {
        if (xQueueReceive(qEStop, &ev, portMAX_DELAY) == pdTRUE) {
            int64_t t_start = esp_timer_get_time();
            gpio_set_level(LED_GPIO, 1);

            g_belt.set_rpm = 0.f;
            cpu_tight_loop_us(900);

            int64_t t_end = esp_timer_get_time();
            log_csv("TASK", 0, ev.t_evt_us, "SAFETY", t_start, t_end, NULL);
            gpio_set_level(LED_GPIO, 0);
        }
    }
}

// ====== LOAD_TASK (evento Touch A) ======
static void task_inject_load(void *arg) {
    for (;;) {
        if (xSemaphoreTake(semLoad, portMAX_DELAY) == pdTRUE) {
            int64_t t_start = esp_timer_get_time();

            cpu_tight_loop_us(500);

            int64_t t_end = esp_timer_get_time();
            log_csv("TASK", 0, t_start + get_time_offset(), "INJECT_LOAD", t_start, t_end, NULL);
        }
    }
}

// ================= ISR =================
static void IRAM_ATTR touch_isr_handler(void *arg) {
    sort_evt_t evt;
    evt.t_evt_us = esp_timer_get_time() + get_time_offset();
    uint32_t pad_intr = touch_pad_get_status();
    touch_pad_clear_status();

    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if ((pad_intr >> TP_HMI) & 0x01) {
        xSemaphoreGiveFromISR(semHMI, &xHigherPriorityTaskWoken);
        log_csv("ISR", 'C', evt.t_evt_us, "NONE", 0, 0, &xHigherPriorityTaskWoken);
    }
    if ((pad_intr >> TP_OBJ) & 0x01) {
        xQueueSendFromISR(qSort, &evt, &xHigherPriorityTaskWoken);
        log_csv("ISR", 'B', evt.t_evt_us, "NONE", 0, 0, &xHigherPriorityTaskWoken);
    }
    if ((pad_intr >> TP_ESTOP) & 0x01) {
        xQueueSendFromISR(qEStop, &evt, &xHigherPriorityTaskWoken);
        log_csv("ISR", 'D', evt.t_evt_us, "NONE", 0, 0, &xHigherPriorityTaskWoken);
    }
    if ((pad_intr >> TP_LOAD) & 0x01) {
        xSemaphoreGiveFromISR(semLoad, &xHigherPriorityTaskWoken);
        log_csv("ISR", 'A', evt.t_evt_us, "NONE", 0, 0, &xHigherPriorityTaskWoken);
    }
    if (xHigherPriorityTaskWoken) portYIELD_FROM_ISR();
}

// ================= Touch init =================
static void touch_init(void) {
    touch_pad_init();
    touch_pad_set_fsm_mode(TOUCH_FSM_MODE_TIMER);
    touch_pad_set_voltage(TOUCH_HVOLT_2V7, TOUCH_LVOLT_0V5, TOUCH_HVOLT_ATTEN_1V);

    touch_pad_config(TP_HMI, TOUCH_THRESH_NO_USE);
    touch_pad_config(TP_ESTOP, TOUCH_THRESH_NO_USE);
    touch_pad_config(TP_OBJ, TOUCH_THRESH_NO_USE);
    touch_pad_config(TP_LOAD, TOUCH_THRESH_NO_USE);

    touch_pad_filter_start(TOUCHPAD_FILTER_TOUCH_PERIOD);

    uint16_t touch_value;
    touch_pad_read_filtered(TP_HMI, &touch_value);
    touch_pad_set_thresh(TP_HMI, touch_value * 1 / 3);
    touch_pad_read_filtered(TP_ESTOP, &touch_value);
    touch_pad_set_thresh(TP_ESTOP, touch_value * 1 / 3);
    touch_pad_read_filtered(TP_OBJ, &touch_value);
    touch_pad_set_thresh(TP_OBJ, touch_value * 1 / 3);
    touch_pad_read_filtered(TP_LOAD, &touch_value);
    touch_pad_set_thresh(TP_LOAD, touch_value * 1 / 3);

    touch_pad_intr_enable();
    touch_pad_isr_register(touch_isr_handler, NULL);
}

// ====== app_main ======
void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    wifi_init();
    sntp_init_config();
    tcp_init_config();
    udp_init_config();

    gpio_reset_pin(LED_GPIO);
    gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);

    apply_cpu_config();
    esp_task_wdt_deinit();
    qEStop = xQueueCreate(10, sizeof(sort_evt_t));
    semHMI = xSemaphoreCreateBinary();
    semLoad = xSemaphoreCreateBinary();
    qSort = xQueueCreate(10, sizeof(sort_evt_t));
    qLog = xQueueCreate(32, sizeof(log_msg_t));

    touch_init();

    xTaskCreatePinnedToCore(task_enc_sense, "ENC_SENSE", STK, NULL, PRIO_ENC, &hENC, 0);
    xTaskCreatePinnedToCore(task_safety, "SAFETY", STK, NULL, PRIO_ESTOP, &hSAFE, 0);
    xTaskCreatePinnedToCore(task_spd_ctrl, "SPD_CTRL", STK, NULL, PRIO_CTRL, &hCTRL, 0);
    xTaskCreatePinnedToCore(task_sort_act, "SORT_ACT", STK, NULL, PRIO_SORT, &hSORT, 0);
    xTaskCreatePinnedToCore(task_inject_load, "INJECT_LOAD", STK, NULL, PRIO_LOAD, &hLOAD, 0);
    xTaskCreatePinnedToCore(task_logger, "MONITOR_TASK", STK, NULL, 1, NULL, 0);
    xTaskCreatePinnedToCore(vTaskSyncTime, "TIME_TASK", STK, NULL, 1, NULL, 0);

    const esp_timer_create_args_t periodic_timer_args = {.callback = &enc_timer_cb, .name = "enc_tick"};
    esp_timer_handle_t periodic_timer;
    esp_timer_create(&periodic_timer_args, &periodic_timer);
    esp_timer_start_periodic(periodic_timer, ENC_T_MS * 1000);
}
