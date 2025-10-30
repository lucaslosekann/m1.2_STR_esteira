#include "tcp_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "sntp_client.h"
#include "structs.h"

static const char *TAG = "TCP";

extern QueueHandle_t qEStop;
extern QueueHandle_t qSort;

static int sock;
static struct sockaddr_in dest = {0};
void tcp_receive_task(void *arg);
void tcp_init_config(void) {
    // Create TCP socket
    sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (sock < 0) {
        printf("Unable to create socket: errno %d\n", errno);
        abort();
    }

    // Configure destination
    dest.sin_family = AF_INET;
    dest.sin_port = htons(PC_PORT);
    inet_pton(AF_INET, PC_IP, &dest.sin_addr.s_addr);

    // Connect to server
    int err = connect(sock, (struct sockaddr *)&dest, sizeof(dest));
    if (err < 0) {
        printf("Socket unable to connect: errno %d\n", errno);
        close(sock);
        sock = -1;

        abort();
    }
    printf("Connected to %s:%d\n", PC_IP, PC_PORT);

    xTaskCreate(tcp_receive_task, "tcp_receive_task", 4096, NULL, 5, NULL);
}

void tcp_receive_task(void *arg) {
    uint8_t buffer[CMD_SIZE];

    while (1) {
        int len = recv(sock, buffer, sizeof(buffer), 0);
        if (len <= 0) {
            ESP_LOGW(TAG, "Conexão encerrada ou erro: %d", len);
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        if (len != CMD_SIZE) {
            ESP_LOGW(TAG, "Pacote incompleto: %d bytes", len);
            continue;
        }

        // Valida comando
        if (buffer[0] == 0x55 && buffer[1] == 0xAA) {
            uint8_t action = buffer[2];

            uint64_t timestamp_us;
            memcpy(&timestamp_us, &buffer[3], sizeof(uint64_t));

            ESP_LOGI(TAG, "Comando recebido: %02X, timestamp: %llu ms", action, timestamp_us);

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
            ESP_LOGW(TAG, "Comando inválido: %02X %02X", buffer[0], buffer[1]);
        }
    }
}

void tcp_transmit(log_msg_t msg) {
    if (sock < 0) {
        printf("Socket not connected\n");
        return;
    }

    int err = send(sock, &msg, sizeof(msg), 0);
    if (err < 0) {
        printf("Error occurred during sending: errno %d\n", errno);
        close(sock);
        sock = -1;
    }
}
