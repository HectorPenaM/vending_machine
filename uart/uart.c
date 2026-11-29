#include <stdio.h>
#include <string.h>
#include "driver/uart.h"
#include "uart_api.h"

#define UART_API_RX_BUF_SIZE    (1024)
#define UART_API_READ_CHUNK     (20)

static const uart_config_t uart_config = {
    .baud_rate = 9600,
    .data_bits = UART_DATA_8_BITS,
    .parity = UART_PARITY_DISABLE,
    .stop_bits = UART_STOP_BITS_1,
    .flow_ctrl = UART_HW_FLOWCTRL_DISABLE
};

/* Line currently being assembled */
static char line_buf[UART_API_LINE_MAX];
static size_t line_pos = 0;

esp_err_t uart_api_init(void)
{
    /* Empty the stream buffer */
    fflush(stdout);

    /* Wait for UART to finish transmitting any previous data */
    uart_wait_tx_idle_polling(UART_API_PORT);

    /* Configure the UART */
    esp_err_t err = uart_param_config(UART_API_PORT, &uart_config);
    if (err != ESP_OK)
    {
        return err;
    }

    /* Install UART driver */
    return uart_driver_install(
        UART_API_PORT,          // UART port number
        UART_API_RX_BUF_SIZE,   // RX buffer size
        0,                      // TX buffer size
        0,                      // Queue size
        NULL,                   // Event queue handle
        0                       // Interrupt allocation flags
    );
}

int32_t uart_api_read_line(char *buf, size_t buf_size, TickType_t timeout)
{
    char temp_buff[UART_API_READ_CHUNK] = {0};
    int32_t ret = 0;

    if ((buf == NULL) || (buf_size == 0))
    {
        return 0;
    }

    /* Read UART RX buffer */
    int32_t len = uart_read_bytes(UART_API_PORT, temp_buff, sizeof(temp_buff), timeout);

    /* Nothing received */
    if (len <= 0)
    {
        return 0;
    }

    /* Loop through the message looking for an Enter keystroke */
    for (int32_t k = 0; k < len; k++)
    {
        char c = temp_buff[k];

        if ((c == '\r') || (c == '\n'))
        {
            /* Terminate a non-empty line; ignore stray line endings */
            if (line_pos > 0)
            {
                line_buf[line_pos] = '\0';
                strncpy(buf, line_buf, buf_size - 1);
                buf[buf_size - 1] = '\0';
                ret = (int32_t)strlen(buf);
                line_pos = 0;
            }
        }
        else if (line_pos < sizeof(line_buf) - 1)
        {
            line_buf[line_pos++] = c;
        }
    }

    return ret;
}
