#include "udp_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "sntp_client.h"
#include "structs.h"
static const char *TAG = "UDP";

static int sock;
static struct sockaddr_in dest = {0};

void udp_receive_task(void *arg);
void udp_init_config(void) {
    ESP_LOGI("UDP", "%s", PC_IP);
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    dest.sin_family = AF_INET;
    dest.sin_port = htons(PC_PORT);
    inet_pton(AF_INET, PC_IP, &dest.sin_addr.s_addr);
    xTaskCreate(udp_receive_task, "udp_receive_task", 4096, NULL, 5, NULL);
}

void udp_receive_task(void *arg) {
    uint8_t buffer[CMD_SIZE];
    struct sockaddr_in src;
    socklen_t addr_len = sizeof(src);

    while (1) {
        int len = recvfrom(sock, buffer, sizeof(buffer), 0, (struct sockaddr *)&src, &addr_len);
        if (len <= 0) {
            ESP_LOGW(TAG, "Erro ao receber UDP: %d", len);
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        if (len != CMD_SIZE) {
            ESP_LOGW(TAG, "Pacote UDP incompleto: %d bytes", len);
            continue;
        }

        // Valida comando
        if (buffer[0] == 0x55 && buffer[1] == 0xAA) {
            uint8_t action = buffer[2];
            uint64_t timestamp_us;
            memcpy(&timestamp_us, &buffer[3], sizeof(uint64_t));

            ESP_LOGI(TAG, "Comando UDP recebido: %02X, timestamp: %llu us", action, timestamp_us);

            sort_evt_t evt;
            evt.t_evt_us = timestamp_us;

            switch (action) {
            case 0x01:
                ESP_LOGI(TAG, "Acionando SAFETY_TASK");
                xQueueSend(qEStop, &evt, 0);
                break;
            case 0x02:
                ESP_LOGI(TAG, "Acionando SORT_ACT");
                xQueueSend(qSort, &evt, 0);
                break;
            }
        } else {
            ESP_LOGW(TAG, "Comando UDP inválido: %02X %02X", buffer[0], buffer[1]);
        }
    }
}
void udp_transmit(log_msg_t msg) {
    // static int seq = 0;
    sendto(sock, &msg, sizeof(msg), 0, (struct sockaddr *)&dest, sizeof(dest));
}