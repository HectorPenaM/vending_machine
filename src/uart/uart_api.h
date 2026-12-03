#ifndef UART_API_H
#define UART_API_H

#include <stddef.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "esp_err.h"
#include "vending_api.h"

/* UART port used for console / user input */
#define UART_API_PORT           (UART_NUM_0)

/* Maximum length of a single input line (including null terminator) */
#define UART_API_LINE_MAX       (32)

/**
 * @brief Configure UART0 (9600 8N1, no flow control) and install the driver.
 *
 * @return ESP_OK on success, otherwise the error from the UART driver.
 */
esp_err_t uart_api_init(void);

/**
 * @brief Poll the UART for input and assemble it into lines.
 *
 * Characters are accumulated internally across calls. When a carriage
 * return or newline terminates a non-empty line, the line is copied into
 * @p buf (null-terminated) and its length is returned.
 *
 * @param buf       Destination buffer for a completed line.
 * @param buf_size  Size of @p buf in bytes.
 * @param timeout   Maximum time to wait for incoming bytes.
 *
 * @return Length of the completed line (> 0), or 0 if no complete line yet.
 */
int32_t uart_api_read_line(char *buf, size_t buf_size, TickType_t timeout);

#endif // UART_API_H
