#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "main.h"
#include "vending_api.h"
#include "uart_api.h"
#include "user_input_api.h"
#include "freertos/queue.h"

TaskHandle_t user_input_task_handle = NULL;
TaskHandle_t vending_machine_task_handle = NULL;
TaskHandle_t display_task_handle = NULL;
TaskHandle_t fault_gen_task_handle = NULL;
TaskHandle_t error_handler_task_handle = NULL;

/* Parsed user commands (vm_cmd_t): user_input_task -> vending_machine_task */
QueueHandle_t cmd_queue = NULL;

/* Display refresh requests (uint8_t, value unused): vending/error handler tasks -> display_task */
QueueHandle_t snapshot_trigger_queue = NULL;

/* Fault ids 1-4 (uint8_t): fault_gen_task and T1-T4 commands -> error_handler_task */
QueueHandle_t fault_queue = NULL;


void app_main(void)
{
    uart_api_init();

    /* Create the state mutex, load the factory inventory and print the welcome banner */
    vending_machine_init();

    cmd_queue = xQueueCreate(10, sizeof(vm_cmd_t));
    if(cmd_queue == NULL)
    {
        printf("Failed to create command queue\n");
        return;
    }

    snapshot_trigger_queue = xQueueCreate(10, sizeof(uint8_t));
    if(snapshot_trigger_queue == NULL)
    {
        printf("Failed to create trigger queue\n");
        return;
    }

    fault_queue = xQueueCreate(4, sizeof(uint8_t));
    if(fault_queue == NULL)
    {
        printf("Failed to create fault queue\n");
        return;
    }

    /* Create user input task */
    xTaskCreatePinnedToCore(&user_input_task,           /* Task address */
        "user_input_task",                              /* Task name */
        TASK_STACK_SIZE,                                /* Stack size in bytes */
        NULL,                                           /* Parameters */
        PRIO_USER_INPUT,                                /* Priority */
        &user_input_task_handle,                        /* Handle */
        TASK_CORE_ID                                    /* Core ID */
    );

    /* Create vending machine task */
    xTaskCreatePinnedToCore(&vending_machine_task,      /* Task address */
        "vending_machine_task",                         /* Task name */
        TASK_STACK_SIZE,                                /* Stack size in bytes */
        NULL,                                           /* Parameters */
        PRIO_VENDING,                                   /* Priority */
        &vending_machine_task_handle,                   /* Handle */
        TASK_CORE_ID                                    /* Core ID */
    );

    /* Create display task */
    xTaskCreatePinnedToCore(&display_task,              /* Task address */
        "display_task",                                 /* Task name */
        TASK_STACK_SIZE,                                /* Stack size in bytes */
        NULL,                                           /* Parameters */
        PRIO_DISPLAY,                                   /* Priority */
        &display_task_handle,                           /* Handle */
        TASK_CORE_ID                                    /* Core ID */
    );

    /* Create fault generating task */
    xTaskCreatePinnedToCore(&fault_gen_task,            /* Task address */
        "fault_gen_task",                               /* Task name */
        TASK_STACK_SIZE,                                /* Stack size in bytes */
        NULL,                                           /* Parameters */
        PRIO_FAULT_GEN,                                 /* Priority */
        &fault_gen_task_handle,                         /* Handle */
        TASK_CORE_ID                                    /* Core ID */
    );

    /* Create error handling task */
    xTaskCreatePinnedToCore(&error_handler_task,        /* Task address */
        "error_handler_task",                           /* Task name */
        TASK_STACK_SIZE,                                /* Stack size in bytes */
        NULL,                                           /* Parameters */
        PRIO_ERROR_HANDLER,                             /* Priority */
        &error_handler_task_handle,                     /* Handle */
        TASK_CORE_ID                                    /* Core ID */
    );

    /* Trigger status display after startup */
    uint8_t trigger = 1;
    xQueueSend(snapshot_trigger_queue, &trigger, 0);
}

void user_input_task(void *pvParameters)
{
    while(1)
    {
        char input_buffer[UART_API_LINE_MAX] = {0};

        /* Wait up to 50 ms for a complete line from the UART */
        int32_t ret = uart_api_read_line(input_buffer, sizeof(input_buffer), pdMS_TO_TICKS(50));

        if(ret > 0)
        {
            /* Echo the received line so it appears in the log */
            printf("Message received: %s\n", input_buffer);

            vm_cmd_t cmd;
            if(parse_command(input_buffer, &cmd))
            {
                /* Check if the command is a test fault command
                 These are only for testing purposes */
                if(cmd.type == CMD_TEST_FAULT)
                {
                    /* fault_queue items are 1 byte, so copy the id into a uint8_t before sending */
                    uint8_t fault_id = (uint8_t)cmd.value;
                    if(xQueueSend(fault_queue, &fault_id, pdMS_TO_TICKS(50)) != pdTRUE)
                    {
                        printf("Failed to send fault to queue\n");
                    }
                }
                else
                {
                    if((xQueueSend(cmd_queue, &cmd, pdMS_TO_TICKS(50)) != pdTRUE))
                    {
                        printf("Failed to send command to queue\n");
                    }

                }
            }
            else
            {
                printf("Invalid command: %s\n", input_buffer);
            }
        }
    }
}

void vending_machine_task(void *pvParameters)
{
    while(1)
    {
        vm_cmd_t cmd;
        if(xQueueReceive(cmd_queue, &cmd, portMAX_DELAY) == pdTRUE)
        {
            /* The FSM locks the shared state, applies the command and returns a copy of the result */
            vm_report_t report = vending_machine_fsm(&cmd);

            /* Print after the FSM has released the mutex, using only the report */
            print_transaction_message(&cmd, &report);

            /* Refresh the display only when stock, stored coins or fault state changed, or the user asked */
            if((report.result == VM_DISPENSED) || (cmd.type == CMD_STATUS)
                || (report.result == VM_FIXED) || (report.result == VM_FIX_FAILED_RESET)
                || (report.result == VM_RESET_DONE))
            {
                uint8_t trigger = 1;
                if(xQueueSend(snapshot_trigger_queue, &trigger, pdMS_TO_TICKS(50)) != pdTRUE)
                {
                    printf("Failed to send display trigger to queue\n");
                }
            }
        }
    }
}

void display_task(void *pvParameters)
{
    while(1)
    {
        /* The trigger value is unused; receiving it is the signal to refresh */
        uint8_t trigger;
        if(xQueueReceive(snapshot_trigger_queue, &trigger, portMAX_DELAY) == pdTRUE)
        {
            display_status();
        }
    }
}

void fault_gen_task(void *pvParameters)
{
    while(1)
    {
        /* Draw 1..FAULT_MAX; a fault occurs with probability (FAULT_COUNT - 1) / FAULT_MAX per period */
        uint8_t trigger_fault = esp_random() % FAULT_MAX + 1;

        if(trigger_fault < FAULT_COUNT)
        {
            /* Zero timeout as not to block.
             if the queue is full the machine is already faulted, so dropping is fine */
            if(xQueueSend(fault_queue, &trigger_fault, 0) != pdTRUE)
            {
                printf("Failed to send fault to queue\n");
            }
        }

        vTaskDelay(pdMS_TO_TICKS(FAULT_PERIOD_MS));
    }
}

void error_handler_task(void *pvParameters)
{
    while(1)
    {
        uint8_t trigger_fault;
        if(xQueueReceive(fault_queue, &trigger_fault, portMAX_DELAY) == pdTRUE)
        {
            /* Lock the shared state, move the machine to FAULT (refunding any credit) and get a report */
            vm_report_t report = vm_raise_fault((vm_fault_t)trigger_fault);

            if(report.result == VM_ERR_INVALID)
            {
                printf("Invalid fault detected\n");
            }
            else
            {
                /* cmd is NULL because a fault is not a user command */
                print_transaction_message(NULL, &report);

                /* Send a trigger to update the display */
                uint8_t trigger = 1;
                if(xQueueSend(snapshot_trigger_queue, &trigger, pdMS_TO_TICKS(50)) != pdTRUE)
                {
                    printf("Failed to send display trigger to queue\n");
                }
            }
        }
    }
}

