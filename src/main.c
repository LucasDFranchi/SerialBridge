#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"

#define BUF_SIZE 1024

// UART pins
#define UART1_TX_PIN 25
#define UART1_RX_PIN 26
#define UART2_TX_PIN 17
#define UART2_RX_PIN 16

// MAX485 DE/RE pin
#define RS485_DE_RE_PIN 27

static const char* TAG = "RS485_BRIDGE";

// -------------------- UART Initialization --------------------
void uart_init()
{
    uart_config_t uart1_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_2,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE
    };

    uart_config_t uart2_config = {
        .baud_rate = 9600,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE
    };

    // UART1
    uart_driver_install(UART_NUM_1, BUF_SIZE * 2, BUF_SIZE * 2, 0, NULL, 0);
    uart_param_config(UART_NUM_1, &uart1_config);
    uart_set_pin(UART_NUM_1, UART1_TX_PIN, UART1_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);

    // UART2
    uart_driver_install(UART_NUM_2, BUF_SIZE * 2, BUF_SIZE * 2, 0, NULL, 0);
    uart_param_config(UART_NUM_2, &uart2_config);
    uart_set_pin(UART_NUM_2, UART2_TX_PIN, UART2_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);

    ESP_LOGI(TAG, "UART1 (RS485) and UART2 (TTL) initialized");
}

// -------------------- MAX485 Initialization --------------------
void rs485_init()
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << RS485_DE_RE_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);

    gpio_set_level(RS485_DE_RE_PIN, 0); // Start in receive mode
    ESP_LOGI(TAG, "RS485 DE/RE pin initialized to receive mode");
}

// -------------------- RS485 Send/Receive --------------------
void uart1_rs485_send(const uint8_t* data, size_t len)
{
    gpio_set_level(RS485_DE_RE_PIN, 1);      // Transmit mode
    vTaskDelay(pdMS_TO_TICKS(1));            // DE settle time

    uart_write_bytes(UART_NUM_1, (const char*)data, len);
    uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(200));

    gpio_set_level(RS485_DE_RE_PIN, 0);      // Back to receive
}

int uart1_rs485_receive(uint8_t* buf, size_t buf_size, TickType_t timeout)
{
    gpio_set_level(RS485_DE_RE_PIN, 0);      // Ensure receive mode
    return uart_read_bytes(UART_NUM_1, buf, buf_size, timeout);
}

// -------------------- UART Bridge Task --------------------
void uart_bridge_task(void *arg)
{
    uint8_t buf[BUF_SIZE];

    while (1)
    {
        // RS485 -> TTL
        int len1 = uart1_rs485_receive(buf, BUF_SIZE, pdMS_TO_TICKS(20));
        if (len1 > 0) {
            uart_write_bytes(UART_NUM_2, (const char*)buf, len1);
            uart_wait_tx_done(UART_NUM_2, pdMS_TO_TICKS(200));
            ESP_LOGI(TAG, "RS485->TTL: %d", len1);
            for (int i = 0; i < len1; i++) {
                ESP_LOGI(TAG, "%02X ", buf[i]);
            }
        }

        // TTL -> RS485
        int len2 = uart_read_bytes(UART_NUM_2, buf, BUF_SIZE, pdMS_TO_TICKS(200));
        if (len2 > 0) {
            uart1_rs485_send(buf, len2);
            ESP_LOGI(TAG, "TTL->RS485: %.*s", len2, buf);
            for (int i = 0; i < len2; i++) {
                ESP_LOGI(TAG, "%02X ", buf[i]);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

// -------------------- app_main --------------------
void app_main()
{
    uart_init();
    rs485_init();

    xTaskCreate(uart_bridge_task, "uart_bridge", 4096, NULL, 10, NULL);
}
