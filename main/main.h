#ifndef MAIN_H
#define MAIN_H

#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "uart_api.h"
#include "vending_api.h"
#include "esp_random.h"

/* Period of the fault generator in milliseconds */
#define FAULT_PERIOD_MS     (30000)

/* Range of the fault generator's random draw (1..FAULT_MAX); values below FAULT_COUNT raise a fault */
#define FAULT_MAX           (12)

/* Stack size of every task in bytes */
#define TASK_STACK_SIZE     (4000)

/* Core that all tasks are pinned to */
#define TASK_CORE_ID        (1)

/* Task priorities as per the assignment:
   - Error handler is highest so a fault is applied before any queued user command.
   - User input and vending run at the same level since neither should starve the other.
   - Fault generator sits below them because it only wakes once per FAULT_PERIOD_MS.
   - Display is lowest because it is cosmetic and can wait until the machine is idle. */
#define PRIO_ERROR_HANDLER  (4)
#define PRIO_USER_INPUT     (3)
#define PRIO_VENDING        (3)
#define PRIO_FAULT_GEN      (2)
#define PRIO_DISPLAY        (1)


/* Reads UART lines, parses them, and sends commands to cmd_queue (T1-T4 go to fault_queue) */
void user_input_task(void *pvParameters);

/* Runs each command from cmd_queue through the FSM, prints the result and requests display updates */
void vending_machine_task(void *pvParameters);

/* Prints the machine status whenever a trigger arrives on snapshot_trigger_queue */
void display_task(void *pvParameters);

/* Periodically draws a random number and sends a fault (1-4) to fault_queue when one occurs */
void fault_gen_task(void *pvParameters);

/* Applies each fault from fault_queue to the machine, prints the fault message and requests a display update */
void error_handler_task(void *pvParameters);

#endif // MAIN_H