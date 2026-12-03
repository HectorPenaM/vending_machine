#include "vending_api.h"

static vm_state_t vm_state = {0};
SemaphoreHandle_t vm_state_mutex;

/* String name of each soda */
static const char *soda_names[] = {"Cola", "Grape", "Orange", "Lime"};

/* Price of each soda in cents */
static const uint32_t soda_prices[SODA_COUNT] = {25, 30, 45, 40};

/* Error messages for each fault */
static const char *error_messages[FAULT_COUNT] = {"", "COMPUTER", "COIN MECHANISM", "JAM", "SECURITY"};


void vending_machine_init(void)
{
    vm_state_mutex = xSemaphoreCreateMutex();

    /* Reset all internal state of the vending machine */
    factory_reset();

    vm_state.state = VM_STATE_IDLE;

    print_welcome_message();

    return;
}

vm_report_t vending_machine_fsm(const vm_cmd_t *cmd)
{
    /* Acquire the mutex to ensure thread safety while accessing the VM state */
    /* This prevents race conditions when multiple threads try to modify the VM state simultaneously */
    xSemaphoreTake(vm_state_mutex, portMAX_DELAY);

    /* Reset the coins to return after the transaction */
    vm_state.coins_to_return = (coin_inventory_t){0, 0, 0};
    
    vm_step_t step = {vm_state.state, VM_OK};

    switch(vm_state.state)
    {
        case VM_STATE_IDLE:
            step = vm_idle_handler(cmd);
            break;
        case VM_STATE_SELECTED:
            step = vm_selected_handler(cmd);
            break;
        case VM_STATE_FAULT:
            step = vm_fault_handler(cmd);
            break; 
        default:
            step.result = VM_ERR_INVALID;
            break;
    }
    vm_state.state = step.next_state;

    /* Finalize the report with the current state and results */
    vm_report_t report = {step.result, 
                          vm_state.state, 
                          vm_state.selected_soda, 
                          vm_state.credit_cents, 
                          vm_state.coins_to_return,
                          vm_state.active_faults
                        };

    /* Clear the soda selection after the transaction */
    if(vm_state.state != VM_STATE_SELECTED)
    {
        clear_soda_selection();
    }
    
    /* Release the mutex after updating the VM state */
    xSemaphoreGive(vm_state_mutex);
    
    return report;
}

static vm_result_t check_soda_available(soda_t soda)
{
    vm_result_t res = VM_OK;
    /* Check if the soda selection is valid */
    if(soda >= SODA_COUNT)
    {
        res = VM_ERR_INVALID;
    }

    /* Check if there are enough sodas available */
    else if(vm_state.sodas[soda] == 0)
    {
        res = VM_ERR_SOLD_OUT;
    }
    return res;
}

vm_step_t vm_idle_handler(const vm_cmd_t *cmd)
{
    vm_step_t step = {VM_STATE_IDLE, VM_OK};

    switch(cmd->type)
    {
        case CMD_SELECT: 
            step.result = check_soda_available(cmd->value); 

            if(step.result == VM_OK)
            {
                vm_state.selected_soda = cmd->value;
                step.next_state = VM_STATE_SELECTED;
            }
            break;
        
        case CMD_COIN: step.result = VM_ERR_SELECT_FIRST; break;
        case CMD_CANCEL: cancel_selection(); break;
        case CMD_FIX: step.result = VM_ERR_NO_FAULT; break;
        case CMD_RESET: step.result = factory_reset(); break;
        case CMD_STATUS: step.result = VM_OK; break;
        default: step.result = VM_ERR_INVALID; break;
    }

    return step;
}

vm_step_t vm_selected_handler(const vm_cmd_t *cmd)
{
    vm_step_t step = {VM_STATE_SELECTED, VM_OK};

    switch(cmd->type)
    {
        case CMD_COIN: 
            step.result = insert_coin(cmd->value);
            if(step.result == VM_DISPENSED)
            {
                step.next_state = VM_STATE_IDLE;
            }
    
            break;
        
        /* If user wants to change the selected soda */
        case CMD_SELECT: 
            step.result = check_soda_available(cmd->value); 
            if(step.result != VM_OK)
            {
                break;
            }
            else if(vm_state.credit_cents >= soda_prices[cmd->value])
            {
                vm_state.selected_soda = cmd->value;
                step.result = try_to_dispense_soda(cmd->value, vm_state.credit_cents, &vm_state.coins_in_storage);
                if(step.result == VM_DISPENSED)
                {
                    step.next_state = VM_STATE_IDLE;
                }
                else
                {
                    step.next_state = VM_STATE_SELECTED;
                }
            }
            else
            {
                vm_state.selected_soda = cmd->value;
                step.next_state = VM_STATE_SELECTED;
            }
            break;

        case CMD_CANCEL: 
            cancel_selection(); 
            step.result = VM_OK;
            step.next_state = VM_STATE_IDLE;
            break;
        case CMD_FIX: step.result = VM_ERR_NO_FAULT; break;
        case CMD_RESET: 
            cancel_selection();
            step.result = factory_reset(); 
            step.next_state = VM_STATE_IDLE;
            break;
        case CMD_STATUS: step.result = VM_OK; break;
        default: step.result = VM_ERR_INVALID; break;
    }

    return step;
}

vm_result_t insert_coin(uint32_t coin_value)
{
    coin_inventory_t coin = convert_coin_value_into_struct(coin_value);
    if(coin.nickels == 0 && coin.dimes == 0 && coin.quarters == 0)
    {
        return VM_ERR_INVALID;
    }
    uint32_t new_credit = vm_state.credit_cents + coin_value;
    soda_t selected_soda = vm_state.selected_soda;
    uint32_t soda_price_cents = soda_prices[selected_soda];
    
    coin_inventory_t temp = {0, 0, 0};
    add_coins(&temp, &vm_state.coins_in_storage);
    add_coins(&temp, &coin);

    /* If total credit is under the soda price, commit new coin*/
    if(new_credit < soda_price_cents)
    {
        vm_state.coins_in_storage = temp;
        vm_state.credit_cents = new_credit;
        add_coins(&vm_state.coins_inserted, &coin);
        return VM_OK;
    }

    return try_to_dispense_soda(selected_soda, new_credit, &temp);
}

vm_result_t try_to_dispense_soda(soda_t soda, uint32_t credit_cents, coin_inventory_t *storage_after_sale)
{
    uint32_t soda_price_cents = soda_prices[soda];
    uint32_t change_amount_cents = credit_cents - soda_price_cents;
    coin_inventory_t change = {0, 0, 0};
    bool make_change_ok = make_change(change_amount_cents, storage_after_sale, &change);
    
    if(make_change_ok)
    {
        vm_state.coins_in_storage = *storage_after_sale;
        vm_state.coins_to_return = change;
        remove_coins(&vm_state.coins_in_storage, &change);
        vm_state.sodas[soda]--;
        end_transaction();
        return VM_DISPENSED;
    }
    
    return VM_ERR_NO_CHANGE;
    
}

void cancel_selection(void)
{
    /* Return all inserted coins to the user */
    vm_state.coins_to_return = vm_state.coins_inserted;
    remove_coins(&vm_state.coins_in_storage, &vm_state.coins_to_return);
    end_transaction();
}

bool make_change(uint32_t amount_to_return, coin_inventory_t *available, coin_inventory_t *out)
{
    uint32_t best_count = UINT32_MAX;

    /* Find upper limit of quarters to consider */
    uint32_t max_num_of_quarters = MIN(available->quarters, (amount_to_return / QUARTER_VALUE_CENTS));
    for(int32_t q = max_num_of_quarters; q >= 0; q--)
    {
        int32_t rest = amount_to_return - QUARTER_VALUE_CENTS * q;

        /* Find upper limit of dimes to consider */
        uint32_t max_num_of_dimes = MIN(available->dimes, (rest / DIME_VALUE_CENTS));
        for(int32_t d = max_num_of_dimes; d >= 0; d--)
        {
            int32_t rest2 = rest - DIME_VALUE_CENTS * d;
            int32_t n = rest2 / NICKEL_VALUE_CENTS;

            /* Check if there are enough nickels to cover the remainder */
            if(n <= available->nickels)
            {
                /* If better count found, update the running tally */
                if ((q + d + n) < best_count)
                {
                    best_count = q + d + n;
                    out->quarters = q;
                    out->dimes = d;
                    out->nickels = n;
                }
            }
        }
    }

    /* Return wether a possible change has been found! */
    return (best_count != UINT32_MAX);  

}

void add_coins(coin_inventory_t *dst, coin_inventory_t *src)
{
    dst->nickels += src->nickels;
    dst->dimes += src->dimes;
    dst->quarters += src->quarters;
}

void remove_coins(coin_inventory_t *dst, coin_inventory_t *src)
{
    dst->nickels -= src->nickels;
    dst->dimes -= src->dimes;
    dst->quarters -= src->quarters;
}

void end_transaction(void)
{
    vm_state.credit_cents = 0;
    vm_state.coins_inserted = (coin_inventory_t){0, 0, 0};
}

coin_inventory_t convert_coin_value_into_struct(uint32_t coin_value)
{
    if(coin_value == QUARTER_VALUE_CENTS)
    {
        return (coin_inventory_t){0, 0, 1};
    }

    if(coin_value == DIME_VALUE_CENTS)
    {
        return (coin_inventory_t){0, 1, 0};
    }

    if(coin_value == NICKEL_VALUE_CENTS)
    {
        return (coin_inventory_t){1, 0, 0};
    }

    return (coin_inventory_t){0, 0, 0};
}

static void print_coins_refunded(const coin_inventory_t *coins)
{
    if( (coins->nickels != 0) || 
        (coins->dimes != 0) || 
        (coins->quarters != 0) )
    {
        printf("Refund: ");
        print_coins(coins);
    }
    
}

void print_transaction_message(const vm_cmd_t *cmd, const vm_report_t *report)
{
    /* cmd may be NULL unless report->result == VM_OK, only dereference it inside case VM_OK */
    switch(report->result)
    {
        case VM_OK:
            switch(cmd->type)
            {
                case CMD_COIN:
                    printf("Credit: %lu cents, insert %lu more.\n", report->credit_cents, soda_prices[report->soda] - report->credit_cents);
                    break;
                case CMD_SELECT:
                    printf("%s selected - %lu cents. Insert coins. \n", soda_names[report->soda], soda_prices[report->soda]);
                    break;
                case CMD_CANCEL:
                    printf("Selection canceled. Change: ");
                    print_coins(&report->coins_returned);
                    printf("\n");
                    break;
                case CMD_STATUS:
                    break;
                default:
                    //to do: handle other command types if necessary
                    printf("Unknown command type.\n");
                    break;
            }
            break;
    
        case VM_DISPENSED:
            printf("Enjoy your %s! Change: ", soda_names[report->soda]);
            print_coins(&report->coins_returned);
            printf("\n");
            break;
    
        case VM_ERR_SOLD_OUT:
            printf("Sorry, that soda is sold out.\n");
            break;

        case VM_ERR_SELECT_FIRST:
            printf("Please select a soda first.\n");
            break;
        
        case VM_ERR_NO_CHANGE:
            printf("Sorry, cannot make change. Insert smaller coins or cancel.\n");
            break;
        
        case VM_ERR_INVALID:
            printf("Invalid input.\n");
            break;
        
        case VM_ERR_NO_FAULT:
            printf("No fault to fix.\n");
            break;
        
        case VM_FIXED:
            printf("Fault fixed. Machine ready.\n");
            break;
        
        case VM_FIX_FAILED_RESET:
            printf("Self-test failed. Factory reset performed. Machine ready.\n");
            break;

        case VM_ERR_RESET_REQUIRED:
            printf("Security fault cannot be fixed. Type RESET.\n");
            break;

        case VM_RESET_DONE:
            printf("Factory reset complete.\n");
            print_coins_refunded(&report->coins_returned);
            break;

        case VM_ERR_FAULT:
            printf("Out of service. "); 
            print_faults(report->active_faults);
            printf("Type FIX or RESET.\n");
            break;
        
        case VM_FAULT_RAISED:
            printf("*** WOOP WOOP FAULT RAISED WOOP WOOP ***\n");
            print_faults(report->active_faults);
            printf("\n");

            print_coins_refunded(&report->coins_returned);

            printf("Machine out of service. Type FIX or RESET.\n");
            break;
        
        default:
            break;
    }
}

void print_coins(const coin_inventory_t *coins)
{
    printf("Nickels: %lu, Dimes: %lu, Quarters: %lu\n", coins->nickels, coins->dimes, coins->quarters);
}

static bool exact_change_required(coin_inventory_t *coins_in_storage)
{
    coin_inventory_t out;
    for(uint8_t change_value = NICKEL_VALUE_CENTS; change_value <= MAX_CHANGE_CENTS; change_value+=5)
    {
        if(!make_change(change_value, coins_in_storage, &out))
        {
            return true;
        }
    }
    return false;
}

void display_status(void)
{
    vm_state_t state_copy;

    /* Take the mutex and make a copy of the current state of the vendin machine */
    xSemaphoreTake(vm_state_mutex, portMAX_DELAY);
    state_copy = vm_state;
    xSemaphoreGive(vm_state_mutex);


    bool exact_change_needed = exact_change_required(&state_copy.coins_in_storage);

    printf("----------------------------------\n");
    printf("%-4s%-9s%-8s%s\n", "#", "Soda", "Price", "Left");
    for(soda_t soda = 0; soda < SODA_COUNT; soda++)
    {
        printf("%-4d%-9s$0.%02lu   %2lu\n",
               (uint8_t)(soda + 1), 
               soda_names[soda], 
               soda_prices[soda], 
               state_copy.sodas[soda]
        );
    }
    printf("Coins: \n");
    print_coins(&state_copy.coins_in_storage);
    if(exact_change_needed)
    {
        printf("[EXACT_CHANGE_REQUIRED]\n");
    }
    if(state_copy.state == VM_STATE_FAULT)
    {
        printf("[OUT OF SERVICE]\n");
        print_faults(state_copy.active_faults);
        printf("\n");
    }
    printf("----------------------------------\n");
}

void clear_soda_selection(void)
{
    vm_state.selected_soda = VM_SODA_NONE;
}

vm_result_t factory_reset(void)
{
    vm_state.coins_in_storage.nickels = 40;
    vm_state.coins_in_storage.dimes = 20;
    vm_state.coins_in_storage.quarters = 8;
    vm_state.sodas[COLA] = 10;
    vm_state.sodas[GRAPE] = 10;
    vm_state.sodas[ORANGE] = 10;
    vm_state.sodas[LIME] = 10;
    vm_state.active_faults = 0;
    vm_state.selected_soda = VM_SODA_NONE;
    end_transaction();

    return VM_RESET_DONE;
}

vm_report_t vm_raise_fault(vm_fault_t fault)
{
    if((fault == FAULT_NONE) || fault >= FAULT_COUNT)
    {
        return (vm_report_t){.result = VM_ERR_INVALID};
    }

    xSemaphoreTake(vm_state_mutex, portMAX_DELAY);

    /* Reset the coins before applying the fault */
    vm_state.coins_to_return = (coin_inventory_t){0, 0, 0};

    if(vm_state.state == VM_STATE_SELECTED)
    {
        cancel_selection();
    }

    vm_state.active_faults |= FAULT_BIT(fault);

    vm_state.state = VM_STATE_FAULT;

    /* Finalize the report with the current state and results */
    vm_report_t report = {VM_FAULT_RAISED, 
                          vm_state.state, 
                          vm_state.selected_soda, 
                          vm_state.credit_cents, 
                          vm_state.coins_to_return,
                          vm_state.active_faults
                        };

    clear_soda_selection();

    xSemaphoreGive(vm_state_mutex);

    return report;
}

vm_step_t vm_fault_handler(const vm_cmd_t *cmd)
{
    vm_step_t step = {VM_STATE_FAULT, VM_ERR_FAULT};

    switch(cmd->type)
    {
        case CMD_COIN:
        case CMD_SELECT:
        case CMD_CANCEL:
            break;

        case CMD_STATUS:
            step.result = VM_OK;
            break;
        
        case CMD_RESET:
            step.result = factory_reset();
            step.next_state = VM_STATE_IDLE;
            break;
        
        case CMD_FIX:
            /* Clear faults that can be fixed with the FIX command */
            vm_state.active_faults &= ~FAULT_BIT(FAULT_COIN_MECH);
            vm_state.active_faults &= ~FAULT_BIT(FAULT_JAM);

            /* Check if computer fault is ON*/
            if(vm_state.active_faults & FAULT_BIT(FAULT_COMPUTER))
            {
                /* Simulate a 50% chance of fixing the computer fault */
                if(esp_random() % 2 == 0)
                {
                    vm_state.active_faults &= ~FAULT_BIT(FAULT_COMPUTER);
                }
                else
                {
                    factory_reset();
                    step.result = VM_FIX_FAILED_RESET;
                    step.next_state = VM_STATE_IDLE;
                    break;
                }
            }

            /* Check if there is a security fault*/
            if(vm_state.active_faults & FAULT_BIT(FAULT_SECURITY))
            {
                step.result = VM_ERR_RESET_REQUIRED;
                break;
            }

            /* If no faults remain, the FIX command was successful */
            step.result = VM_FIXED;
            step.next_state = VM_STATE_IDLE;
            break;
        default:
            break;
        
    }

    return step;
}

void print_faults(uint32_t mask)
{
    printf("Faults: ");
    for(vm_fault_t fault = FAULT_COMPUTER; fault < FAULT_COUNT; fault++)
    {
        
        if(mask & FAULT_BIT(fault))
        {
            printf("(%s) ", error_messages[fault]);
        }
    }
}

void print_welcome_message(void)
{
    printf("==================================\n");
    printf("       SODA VENDING MACHINE\n");
    printf("==================================\n");
    printf("How to buy:\n");
    printf("  1. Select a soda:  1-4  or  COLA / GRAPE / ORANGE / LIME\n");
    printf("  2. Insert coins:   N = 5c   D = 10c   Q = 25c\n");
    printf("  Your soda is dispensed automatically when paid,\n");
    printf("  along with any change.\n");
    printf("\n");
    printf("Other commands:\n");
    printf("  C / CANCEL   cancel and refund your coins\n");
    printf("  S / STATUS   show stock, prices and coins\n");
    printf("\n");
    printf("If the machine is OUT OF SERVICE:\n");
    printf("  FIX          attempt repair (jam, coin mech, computer)\n");
    printf("  RESET        factory reset (required for security faults)\n");
    printf("\n");
    printf("Service:  T1-T4  inject fault (computer, coin mech, jam, security)\n");
    printf("\n");
    printf("Commands are not case-sensitive. Prices are listed below.\n");
    printf("==================================\n");
}
