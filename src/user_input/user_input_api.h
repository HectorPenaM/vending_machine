#ifndef USER_INPUT_H
#define USER_INPUT_H

#include "uart_api.h"
#include "vending_api.h"
#include <string.h>
#include <ctype.h>

typedef struct
{
    const char *name;
    vm_cmd_t cmd;
} cmd_entry_t;

bool parse_command(const char *input, vm_cmd_t *cmd);

#endif // USER_INPUT_H