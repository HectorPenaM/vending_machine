# Soda Vending Machine (FreeRTOS on ESP32)

EEL5862 Real-Time Systems, Graduate Assessment.

A soda vending machine simulated on an ESP32-WROOM and controlled through a serial terminal. The machine sells four sodas, accepts nickels, dimes and quarters, gives change using the fewest coins, refunds on cancel, and handles random faults that take it out of service. It is built with ESP-IDF in C on FreeRTOS, using five tasks that communicate through queues and share state under a mutex.

## Building and running

Requirements: ESP-IDF 6.1, an ESP32-WROOM board connected over USB.

```
idf.py build
idf.py -p <PORT> flash
idf.py -p <PORT> monitor -b 9600
```

The application runs the console UART at **9600 baud**. The ROM bootloader prints at 115200, so the first few lines of output look garbled at 9600. Everything after the welcome banner is readable.

The firmware image is `build/vending_machine.bin`.

## Using the machine

On startup the machine prints a welcome banner, then a status table with the stock, prices, and coins in storage.

**Buying a soda:** select first, then pay.

1. Select a soda with `1`–`4` or by name.
2. Insert coins. The soda is dispensed automatically as soon as the credit covers the price, along with any change.

| Soda | Select | Price |
|---|---|---|
| Cola | `1` / `COLA` | $0.25 |
| Grape | `2` / `GRAPE` | $0.30 |
| Orange | `3` / `ORANGE` | $0.45 |
| Lime | `4` / `LIME` | $0.40 |

| Command | Meaning |
|---|---|
| `N` / `5` | insert a nickel |
| `D` / `10` | insert a dime |
| `Q` / `25` | insert a quarter |
| `C` / `CANCEL` | cancel and refund the inserted coins |
| `S` / `STATUS` | show stock, prices, coins in storage and active faults |
| `FIX` | try to repair the machine when it is out of service |
| `RESET` | factory reset: restock, refill coins, clear all faults |
| `T1`–`T4` | service/test: inject a fault (computer, coin mechanism, jam, security) |

Commands are not case-sensitive, and spaces are ignored.

Selecting a different soda after inserting coins switches the selection. If the credit already covers the new soda's price, it is dispensed immediately.

## Faults

A fault generator task draws a random number every 30 s. With probability 4/12 it raises one of four faults. When a fault is raised, any coins inserted in the current transaction are refunded and the machine goes **out of service**: coins and selections are rejected until it is repaired.

| # | Fault | Repair |
|---|---|---|
| 1 | Computer | `FIX` runs a self-test that passes 50% of the time. On failure the machine performs a factory reset. |
| 2 | Coin mechanism | `FIX` |
| 3 | Jam | `FIX` |
| 4 | Security | `RESET` only |

Faults can stack. For example, a jam followed by a security fault needs `FIX` and then `RESET`, or just `RESET`.

## Architecture

### Tasks

All tasks are pinned to core 1.

| Task | Priority | Role |
|---|---|---|
| `error_handler_task` | 4 | Takes fault ids from `fault_queue` and applies them to the machine. Highest priority, so a fault is applied before any waiting user command. |
| `user_input_task` | 3 | Reads lines from the UART, parses them, and sends commands to `cmd_queue`. `T1`–`T4` go to `fault_queue` instead. |
| `vending_machine_task` | 3 | Runs each command through the state machine and prints the result. |
| `fault_gen_task` | 2 | Periodically generates random faults. |
| `display_task` | 1 | Prints the status table when asked. Lowest priority because it is cosmetic. |

### Queues

| Queue | Item | From → To |
|---|---|---|
| `cmd_queue` | `vm_cmd_t` | user input → vending |
| `fault_queue` | `uint8_t` fault id | fault generator, `T1`–`T4` → error handler |
| `snapshot_trigger_queue` | `uint8_t` (value unused) | vending, error handler → display |

### Shared state

All machine state (stock, coins, credit, selection, faults, FSM state) lives in one `vm_state_t` struct in `vending.c`, protected by one mutex. Only two functions change it, and both follow the same pattern: take the mutex, apply the change, copy the result into a `vm_report_t`, release the mutex, return the report.

- `vending_machine_fsm(cmd)`, called by the vending task for user commands
- `vm_raise_fault(fault)`, called by the error handler task for faults

The calling task prints from the report after the mutex is released, so no output happens while the lock is held. The display task copies the state under the mutex and prints from the copy.

### State machine

```
            select (in stock)                  credit >= price
   IDLE ─────────────────────────► SELECTED ───────────────────► IDLE (dispense + change)
     ▲                                │
     └──────── cancel / reset ────────┘

   any state ── fault raised (error handler) ──► FAULT
   FAULT ── FIX (no security fault) / RESET ──► IDLE
```

Each state has a handler (`vm_idle_handler`, `vm_selected_handler`, `vm_fault_handler`) that returns the next state and a result code. Only `vending_machine_fsm` writes the state.

### Change-making

Change is at most 20¢. `make_change` does a bounded exhaustive search over quarters and dimes (nickels make up the remainder) and returns the combination with the fewest coins that the machine actually has. A coin is accepted only after checking that the resulting change can be made. If it cannot, the coin is rejected and the transaction is left unchanged. The status table shows `[EXACT_CHANGE_REQUIRED]` when any of 5, 10, 15 or 20¢ cannot be made from the coins in storage.

## Design assumptions

- Select-first flow: the user selects a soda before inserting coins. A coin inserted with nothing selected is rejected.
- Inserted coins go into storage immediately and can be used as change in the same transaction. They are also tracked separately, so cancel refunds exactly the coins that were inserted.
- A fault refunds the current transaction when it is raised, so FIX and RESET never need to refund.
- The machine is in the FAULT state if and only if at least one fault is active.
- Factory state: 10 of each soda, 40 nickels, 20 dimes, 8 quarters.

## Project layout

```
main/             app_main, task functions, queue setup, priorities (main.c, main.h)
src/vending/      state, FSM, change-making, faults, all user-facing messages (vending.c, vending_api.h)
src/user_input/   command parser (user_input.c, user_input_api.h)
src/uart/         UART driver setup and line reading (uart.c, uart_api.h)
src/utils/        MIN/MAX helpers
docs/             diagrams, test procedure, user manual
```
