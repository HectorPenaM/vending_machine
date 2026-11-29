#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/Task.h"
#include "main.h"
#include "uart_api.h"


TaskHandle_t user_input_task_handle = NULL;

void app_main(void)
{
    uart_api_init();

    /* Create user input task */
    xTaskCreatePinnedToCore(&user_input_task,       // Task address
        "Task_1_Instance_1",                        // Task name
        4000,                                       // Stack size in bytes
        NULL,                                       // Parameters
        1,                                          // Priority
        &user_input_task_handle,                    // Handle
        0                                           // Core ID
    );
}

void user_input_task(void *pvParameters)
{
    /* Infinite loop */
    while(1)
    {
        char input_buffer[256] = {0};

        int32_t ret = uart_api_read_line(input_buffer, sizeof(input_buffer), pdMS_TO_TICKS(50));

        if(ret > 0)
        {
            /* Print message to UART */
            printf("message received: %s\n", input_buffer);
        }
    }
}
