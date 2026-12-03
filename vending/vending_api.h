#ifndef VENDING_H
#define VENDING_H

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "utils.h"
#include "esp_random.h"

#define NICKEL_VALUE_CENTS      (5)
#define DIME_VALUE_CENTS        (10)
#define QUARTER_VALUE_CENTS     (25)
#define MAX_CHANGE_CENTS        (20)

typedef struct { uint32_t nickels, dimes, quarters; } coin_inventory_t;

/* Soda types; values index soda_names[], soda_prices[] and the stock array */
typedef enum
{
    COLA = 0,
    GRAPE, 
    ORANGE, 
    LIME, 
    SODA_COUNT, 
    VM_SODA_NONE
} soda_t;

/* States of the vending machine FSM */
typedef enum
{
    VM_STATE_IDLE = 0,       /* machine is idle, waiting for user input */
    VM_STATE_SELECTED,       /* a soda has been selected */
    VM_STATE_FAULT,          /* machine is in a fault state */
    VM_STATE_COUNT           
} vm_fsm_state_t;

/* Outcome of a command or fault, reported back to the calling task for printing */
typedef enum
{
    VM_OK,                  /* operation was successful */  
    VM_DISPENSED,           /* soda was successfully dispensed */
    VM_ERR_SOLD_OUT,        /* requested soda is sold out */
    VM_ERR_SELECT_FIRST,    /* error: must select a soda first */
    VM_ERR_INVALID,         /* invalid input or command */
    VM_ERR_NO_FAULT,        /* no fault occurred */
    VM_ERR_NO_CHANGE,       /* not enough change available */
    VM_FAULT_RAISED,        /* fault was raised */
    VM_ERR_FAULT,           /* cannot proceed due to a fault */
    VM_FIXED,               /* fault was successfully fixed */
    VM_FIX_FAILED_RESET,    /* fix attempt failed, reset required */
    VM_ERR_RESET_REQUIRED,  /* reset is required before proceeding */
    VM_RESET_DONE,          /* reset was successfully completed */
} vm_result_t;

/* Types of user commands produced by the input parser */
typedef enum {
    CMD_COIN,           /* insert a coin */
    CMD_SELECT,         /* select a soda */
    CMD_CANCEL,         /* cancel the current selection */
    CMD_FIX,            /* attempt to fix a fault */
    CMD_RESET,          /* perform a factory reset */
    CMD_STATUS,         /* display the current status of the machine */
    CMD_TEST_FAULT      /* test a fault */
} vm_cmd_type_t;

/* Fault types; each value is a bit position in active_faults (see FAULT_BIT) */
typedef enum {
    FAULT_NONE = 0,
    FAULT_COMPUTER,     /* 1: computing system not completely functional */
    FAULT_COIN_MECH,    /* 2: money machine broken, can't accept coins */
    FAULT_JAM,          /* 3: soda can(s) jammed */
    FAULT_SECURITY,     /* 4: security fault / break-in */
    FAULT_COUNT
} vm_fault_t;

#define FAULT_BIT(f)  (1u << (f))

typedef struct {
    vm_cmd_type_t type;   /* what kind of event */
    uint32_t      value;  /* its data, if any */
} vm_cmd_t;

typedef struct {
    vm_fsm_state_t next_state;
    vm_result_t result;
} vm_step_t;

typedef struct {
    coin_inventory_t coins_in_storage;      /* coins in the machine, including any coins inserted during the current transaction */
    coin_inventory_t coins_inserted;        /* coins inserted during the transaction*/
    coin_inventory_t coins_to_return;       /* coins to be returned to the user as change or refund */
    uint32_t         sodas[SODA_COUNT];     /* stock of each soda */
    uint32_t         credit_cents;          /* credit accumulated from inserted coins */
    uint32_t         active_faults;         /* bitmask of active faults */
    soda_t           selected_soda;         /* currently selected soda, or VM_SODA_NONE if none */
    vm_fsm_state_t   state;                 /* current state of the FSM */
} vm_state_t;

typedef struct {
    vm_result_t      result;
    vm_fsm_state_t   state;          /* state after the step */
    soda_t           soda;           /* selected or dispensed soda */
    uint32_t         credit_cents;   /* credit after the step */
    coin_inventory_t coins_returned; /* change or refund */
    uint32_t         active_faults;  /* active faults at the time of the report */
} vm_report_t;

/* Creates the state mutex and loads the factory inventory; call once before starting tasks */
void vending_machine_init(void);

/* Dispenses the soda if change can be made from the given storage; commits storage, stock and change on success */
vm_result_t try_to_dispense_soda(soda_t soda, uint32_t credit_cents, coin_inventory_t *coins_in_storage);

/* FSM handler for the IDLE state; returns the next state and the result of the command */
vm_step_t vm_idle_handler(const vm_cmd_t *cmd);

/* FSM handler for the SELECTED state (coins, re-select, cancel, reset); returns the next state and result */
vm_step_t vm_selected_handler(const vm_cmd_t *cmd);

/* Accepts a coin for the selected soda; commits it, dispenses, or rejects it if change cannot be made */
vm_result_t insert_coin(uint32_t coin_value);

/* Converts a coin value in cents (5, 10, 25) into a one-coin inventory; all zeros if the value is invalid */
coin_inventory_t convert_coin_value_into_struct(uint32_t coin_value);

/* Clears the current soda selection (sets it to VM_SODA_NONE) */
void clear_soda_selection(void);

/* Restores the factory inventory and clears all faults and the current transaction */
vm_result_t factory_reset(void);

/* Refunds the coins inserted in the current transaction and ends it */
void cancel_selection(void);

/* Adds the coin counts in src to dst */
void add_coins(coin_inventory_t *dst, coin_inventory_t *src);

/* Subtracts the coin counts in src from dst */
void remove_coins(coin_inventory_t *dst, coin_inventory_t *src);

/* Zeroes the credit and the inserted-coin tally of the current transaction */
void end_transaction(void);

/* Finds the fewest-coin change for an amount from the available coins; returns false if impossible */
bool make_change(uint32_t amount_to_return, coin_inventory_t *available, coin_inventory_t *out);

/* Runs one command through the state machine under the mutex and returns a report of the result */
vm_report_t vending_machine_fsm(const vm_cmd_t *cmd);

/* Prints the user-facing message for a report; cmd may be NULL unless the result is VM_OK */
void print_transaction_message(const vm_cmd_t *cmd, const vm_report_t *report);

/* Prints the nickel, dime and quarter counts of an inventory */
void print_coins(const coin_inventory_t *coins);

/* Prints the soda stock, prices, stored coins, exact-change and fault flags from a state snapshot */
void display_status(void);

/* Forces the machine into FAULT, refunding any inserted coins; returns a report of the result */
vm_report_t vm_raise_fault(vm_fault_t fault);

/* FSM handler for the FAULT state (FIX, RESET, STATUS); all other commands are rejected */
vm_step_t vm_fault_handler(const vm_cmd_t *cmd);

/* Prints the names of the faults set in the bitmask */
void print_faults(uint32_t mask);

/* Prints the welcome banner and usage instructions */
void print_welcome_message(void);

#endif // VENDING_H