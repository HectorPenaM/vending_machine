#ifndef MAIN_H
#define MAIN_H

#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/Task.h"
#include "uart_api.h"

#define COST_OF_COLA_CENTS      (25)
#define COST_OF_GRAPE_CENTS     (30)
#define COST_OF_ORANGE_CENTS    (45)
#define COST_OF_LIME_CENTS      (40)

/* Task that prints out converted numbers from UART input */
void user_input_task(void *pvParameters);
extern TaskHandle_t user_input_task_handle;

#endif // MAIN_H