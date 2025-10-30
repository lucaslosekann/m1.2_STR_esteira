#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <stdio.h>
typedef struct __attribute__((packed)) {
    int64_t now_us;
    char etype;         // 'I' = ISR, 'T' = TASK
    char touch;         // 'A','B','C','D' ou 0
    int64_t evt_ts_us;  // timestamp do evento (ISR) ou 0
    char task_name[16]; // e.g. "SAFETY"
    int64_t start_us;
    int64_t end_us;
    int32_t seq;
} log_msg_t;

#define PC_IP "10.0.0.238" // IP do PC - use ifconfig (Linux) ou ipconfig (Windows) para achar o IP
#define PC_PORT 6010       // qualquer número entre 0 e 65535
#define CMD_SIZE 11

typedef struct {
    int64_t t_evt_us; // timestamp do toque (para logging/latência)
} sort_evt_t;
extern QueueHandle_t qSort;
extern QueueHandle_t qEStop;

extern inline void log_csv(const char *etype_str, char touch, int64_t evt_ts, const char *task, int64_t start_us, int64_t end_us,
                           BaseType_t *xHigherPriorityTaskWoken);