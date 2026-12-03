#include "user_input_api.h"

static const cmd_entry_t CMD_LIST[] = 
{
    {"N", {CMD_COIN, NICKEL_VALUE_CENTS}},
    {"5", {CMD_COIN, NICKEL_VALUE_CENTS}},
    {"D", {CMD_COIN, DIME_VALUE_CENTS}},
    {"10", {CMD_COIN, DIME_VALUE_CENTS}},
    {"Q", {CMD_COIN, QUARTER_VALUE_CENTS}},
    {"25", {CMD_COIN, QUARTER_VALUE_CENTS}},
    {"COLA", {CMD_SELECT, (uint32_t)COLA}},
    {"1", {CMD_SELECT, (uint32_t)COLA}},
    {"GRAPE", {CMD_SELECT, (uint32_t)GRAPE}},
    {"2", {CMD_SELECT, (uint32_t)GRAPE}},
    {"ORANGE", {CMD_SELECT, (uint32_t)ORANGE}},
    {"3", {CMD_SELECT, (uint32_t)ORANGE}},
    {"LIME", {CMD_SELECT, (uint32_t)LIME}},
    {"4", {CMD_SELECT, (uint32_t)LIME}},
    {"C", {CMD_CANCEL, 0}},
    {"CANCEL", {CMD_CANCEL, 0}},
    {"FIX", {CMD_FIX, 0}},
    {"RESET", {CMD_RESET, 0}},
    {"S", {CMD_STATUS, 0}},
    {"STATUS", {CMD_STATUS, 0}},
    {"T1", {CMD_TEST_FAULT, 1}},
    {"T2", {CMD_TEST_FAULT, 2}},
    {"T3", {CMD_TEST_FAULT, 3}},
    {"T4", {CMD_TEST_FAULT, 4}},
};

#define COMMAND_LIST_SIZE (sizeof(CMD_LIST) / sizeof(CMD_LIST[0]))

bool parse_command(const char *input, vm_cmd_t *cmd)
{
    char input_upper[UART_API_LINE_MAX];
    uint8_t dst_idx = 0;

    /* Copy input to uppercase buffer, ignoring spaces */
    for (uint8_t i = 0; i < sizeof(input_upper) - 1; i++)
    {
        if(input[i] == '\0')
        {
            break;
        }
        else if(input[i] != ' ')
        {
            input_upper[dst_idx++] = toupper((unsigned char)input[i]);
        }
        
    }

    /* Null-terminate the uppercase buffer */
    input_upper[dst_idx] = '\0';

    /* Search the uppercase buffer in the command list */
    for (uint8_t i = 0; i < COMMAND_LIST_SIZE; i++)
    {
        if (strcmp(input_upper, CMD_LIST[i].name) == 0)
        {
            *cmd = CMD_LIST[i].cmd;
            return true;
        }
    }

    /* Command not found */
    return false;
}
