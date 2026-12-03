# Verification and Validation: Test Procedure

## 1. Purpose and scope

These tests verify that the vending machine meets the functional requirements of the assignment: soda selection, coin handling, change-making, cancellation and refunds, inventory tracking, input validation, fault handling, and recovery through FIX and RESET. They also check that the FreeRTOS task structure behaves correctly under randomly generated faults.

The tests are divided into three groups:

| Group | Purpose | Fault generator |
|---|---|---|
| F: Functional | Purchase flow, change, refunds, inventory, parser | effectively disabled |
| X: Fault handling | Each fault type, rejection while faulted, FIX/RESET, refund on fault | effectively disabled; faults injected with `T1`–`T4` |
| S: Soak | Random faults during normal use | enabled, short period |

## 2. Test environment

| Item | Value |
|---|---|
| Board | ESP32-WROOM |
| Framework | ESP-IDF 6.1, FreeRTOS |
| Interface | Serial terminal, `idf.py monitor -b 9600` |
| Factory state | 10 of each soda; 40 nickels, 20 dimes, 8 quarters; no faults |
| Prices | Cola 25¢, Grape 30¢, Orange 45¢, Lime 40¢ |

Each command typed is echoed as `Message received: <input>` before the machine's response. The expected outputs below omit that line.

Coin lists are printed as `Nickels: n, Dimes: d, Quarters: q`. In the tables, this is shortened to `n N, d D, q Q`.

## 3. Test configurations

| Configuration | `FAULT_PERIOD_MS` | Nickels in `factory_reset()` | Used by |
|---|---|---|---|
| C1: Normal, no random faults | 600000 | 40 | F1–F14, F17, X1–X18 |
| C2: No nickels | 600000 | 0 | F15–F16 |
| C3: Soak | 5000 | 40 | S1 |
| Release | 30000 | 40 | final build |

The machine is reset (power cycle or `RESET`) before each group so that every test starts from the factory state, unless the test says it continues from the previous one.

## 4. Functional tests (configuration C1, C2 where noted)

| ID | Input | Expected output | Verifies | Result |
|---|---|---|---|---|
| F1 | `q` | `Please select a soda first.` | Coin rejected before a selection | |
| F2 | `2`, `q`, `n` | `Grape selected - 30 cents. Insert coins.` → `Credit: 25 cents, insert 5 more.` → `Enjoy your Grape! Change: 0 N, 0 D, 0 Q` | Exact payment | |
| F3 | `3`, `q`, `q` | `Orange selected - 45 cents…` → `Credit: 25 cents, insert 20 more.` → `Enjoy your Orange! Change: 1 N, 0 D, 0 Q` | 5¢ change with the fewest coins | |
| F4 | `3`, `d`, `c` | `Orange selected…` → `Credit: 10 cents, insert 35 more.` → `Selection canceled. Change: 0 N, 1 D, 0 Q` | Cancel refunds exactly the inserted coins | |
| F5 | `3`, `q`, `d`, `1` | `Orange selected…` → `Credit: 25…` → `Credit: 35…` → `Enjoy your Cola! Change: 0 N, 1 D, 0 Q` | Re-selecting a cheaper soda with enough credit dispenses immediately | |
| F6 | `4`, `d`, `1` | `Lime selected - 40 cents…` → `Credit: 10 cents, insert 30 more.` → `Cola selected - 25 cents. Insert coins.` | Re-selecting without enough credit switches the selection and keeps the credit | |
| F7 | (continues F6) `q` | `Enjoy your Cola! Change: 0 N, 1 D, 0 Q` | Credit carried across the re-selection (10 + 25 = 35) | |
| F8 | `1`, then `  Q  ` | `Cola selected…` → `Enjoy your Cola!…` | Parser ignores spaces | |
| F9 | `50` | `Invalid command: 50` | Unsupported coin values rejected | |
| F10 | `hello` | `Invalid command: hello` | Unrecognized input rejected | |
| F11 | `fix` | `No fault to fix.` | FIX with no active fault; lowercase input accepted | |
| F12 | `RESET`, then `1`, `q` ten times, then `1` | ten `Enjoy your Cola!` messages → `Sorry, that soda is sold out.` | Stock decreases per sale; sold-out soda cannot be selected | |
| F13 | (continues F12) `2`, `d`, `1`, `q` | `Grape selected…` → `Credit: 10…` → `Sorry, that soda is sold out.` → `Enjoy your Grape! Change: 1 N, 0 D, 0 Q` | A sold-out re-selection keeps the previous selection and credit | |
| F14 | `c` with nothing selected | `Selection canceled. Change: 0 N, 0 D, 0 Q` | Cancel in IDLE is harmless | |
| F15 | **C2.** `S`, then `2`, `d`, `q` | Status shows `[EXACT_CHANGE_REQUIRED]`; `Grape selected…` → `Credit: 10…` → `Sorry, cannot make change. Insert smaller coins or cancel.` | Exact-change flag; a coin that would need impossible change is rejected | |
| F16 | **C2**, (continues F15) `d`, `d` | `Credit: 20 cents, insert 10 more.` → `Enjoy your Grape! Change: 0 N, 0 D, 0 Q` | The rejected coin did not change the credit or the coins in storage | |
| F17 | (after F12) `RESET`, `S` | `Factory reset complete.`; status shows 10 Cola | RESET restores the factory inventory | |

## 5. Fault-handling tests (configuration C1)

Faults are injected with `T1` (computer), `T2` (coin mechanism), `T3` (jam) and `T4` (security). These commands send the fault id to the same `fault_queue` that the fault generator uses, so the injected faults go through the same error handler task and `vm_raise_fault()` path as random faults.

| ID | Input | Expected output | Verifies | Result |
|---|---|---|---|---|
| X1 | `T3` in IDLE | Fault banner; `Faults: (JAM)`; `Machine out of service. Type FIX or RESET.`; status table with `[OUT OF SERVICE]` and `Faults: (JAM)`; no refund line | Fault raised from IDLE; display refreshed | |
| X2 | `q` | `Out of service. Faults: (JAM) Type FIX or RESET.` | Coins rejected while faulted | |
| X3 | `1` | same as X2 | Selection rejected while faulted | |
| X4 | `c` | same as X2 | Cancel rejected while faulted | |
| X5 | `S` | Status table with `[OUT OF SERVICE]` and `Faults: (JAM)` | STATUS still works while faulted | |
| X6 | `FIX` | `Fault fixed. Machine ready.` + status table | FIX clears a jam; machine returns to IDLE | |
| X7 | `T2`, `FIX` | Fault banner with `(COIN MECHANISM)` → `Fault fixed. Machine ready.` | FIX clears a coin-mechanism fault | |
| X8 | `T4`, `FIX` | Fault banner with `(SECURITY)` → `Security fault cannot be fixed. Type RESET.` | FIX cannot clear a security fault; machine stays faulted | |
| X9 | (continues X8) `RESET` | `Factory reset complete.` + status table; no refund line | RESET clears a security fault | |
| X10 | `T3`, `T4`, `FIX` | Second banner lists `(JAM) (SECURITY)` → `Security fault cannot be fixed. Type RESET.` | Faults stack; FIX clears what it can | |
| X11 | (continues X10) `S` | Status table lists only `(SECURITY)` | The jam was cleared by the FIX in X10 | |
| X12 | (continues X11) `RESET` | `Factory reset complete.` | Recovery from stacked faults | |
| X13 | `T1`, `FIX`, repeated at least 6 times | Each FIX prints either `Fault fixed. Machine ready.` or `Self-test failed. Factory reset performed. Machine ready.` | Computer self-test; both outcomes occur | |
| X14 | `RESET`, `S`, `3`, `q`, `d` | Status shows 40 N, 20 D, 8 Q; `Orange selected…` → `Credit: 35 cents, insert 10 more.` | Setup for the refund test | |
| X15 | (continues X14) `T3` | Fault banner; `Refund: 0 N, 1 D, 1 Q`; status table shows 40 N, 20 D, 8 Q and Orange still at 10 | Inserted coins are refunded when a fault is raised; storage and stock restored | |
| X16 | (continues X15) `FIX`, `3`, `q`, `d`, `d` | `Fault fixed…` → … → `Enjoy your Orange! Change: 0 N, 0 D, 0 Q` | Normal purchase works after recovery | |
| X17 | `2`, `q`, `RESET` | `Grape selected…` → `Credit: 25…` → `Factory reset complete.` + `Refund: 0 N, 0 D, 1 Q` | RESET during a transaction refunds the inserted coins first | |
| X18 | `RESET` in IDLE | `Factory reset complete.` with no refund line | RESET with nothing inserted | |

## 6. Soak test (configuration C3)

| ID | Procedure | Expected | Result |
|---|---|---|---|
| S1 | With the fault generator at a 5 s period, use the machine normally for about 3 minutes: buy sodas, cancel, and sometimes wait in SELECTED with credit. | Faults occur at random, on average once every 15 s (5 s × 12/4). Every fault raised in SELECTED with credit prints a refund. A fault raised while already faulted lists all active faults. FIX/RESET always return the machine to service. No crash, watchdog reset, or inconsistent coin or stock counts. | |

## 7. Pass criteria

A test passes when the serial output matches the expected output and, where the test checks state, the status table shows the expected coins, stock and fault flags. The serial logs for each group are included in the appendix.
