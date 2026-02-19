# AT Command Stack — Design Document

## 1. Overview

This module implements a minimal, deterministic AT command stack designed for embedded systems.

Architecture layers:

```
Transport (UART / DMA / IRQ)
        ↓
at_driver  (command queue + lifecycle + timeout + URC routing)
        ↓
at_core    (line tokenizer + classifier)
```

Design goals:

* Zero dynamic allocation
* Deterministic memory usage
* Callback‑driven execution
* Support for interleaved URCs
* Tolerant to partial UART reads
* No NUL‑termination requirement on input stream

---

## 2. Layer Responsibilities

### 2.1 at_core (Parser Layer)

Pure line-oriented state machine.

Responsibilities:

* Accumulate RX bytes
* Extract CRLF‑terminated lines
* Trim whitespace
* Classify lines into:

  * `AT_LINE_ECHO`
  * `AT_LINE_PAYLOAD`
  * `AT_LINE_FINAL`
* Detect final results:

  * OK
  * ERROR
  * +CME ERROR
  * +CMS ERROR

Non-responsibilities:

* No timeout handling
* No queue handling
* No transport awareness
* No URC policy decisions

State held in `at_ctx_t`:

* RX buffer
* Parse indices
* Current command (for echo detection)

The parser is fully deterministic and stateless beyond its buffer window.

---

### 2.2 at_driver (Command Engine Layer)

Implements command lifecycle management.

Responsibilities:

* Fixed-depth command queue
* One active command at a time
* Response aggregation
* Timeout handling via `poll()`
* URC routing
* Echo capture

State machine:

```
IDLE
  ↓ send()
ACTIVE (waiting = true)
  ↓ FINAL or TIMEOUT
COMPLETE (callback invoked)
  ↓ if queue not empty
ACTIVE (next command)
```

Only one command may be active at any time.

---

## 3. Command Flow

### 3.1 Sending

`at_driver_send()`:

1. Enqueue command
2. If no active command → start immediately
3. `start_next()`:

   * Reset parser
   * Reset response structure
   * Store active entry
   * Send `cmd + "\r\n"`
   * Start timeout timer

---

### 3.2 Feeding Data

`at_driver_feed()`:

1. Feed bytes to `at_core`
2. Repeatedly call `at_core_next_event()`
3. For each event:

| Event Type | Behavior                                    |
| ---------- | ------------------------------------------- |
| ECHO       | Store echo in response                      |
| PAYLOAD    | Routed to URC or payload depending on state |
| FINAL      | Complete command and invoke callback        |

URC behavior:

* If `urc_matcher()` returns true → always treated as URC
* If no active command → all payload treated as URC

---

### 3.3 Timeout Handling

Timeout is evaluated via:

```
at_driver_poll(now_ms)
```

If:

```
(now_ms - start_time) >= timeout_ms
```

Then:

* Callback invoked
* Driver transitions to next command

Timeout result policy must be explicitly defined by application.

---

## 4. Memory Model

### 4.1 Zero-Copy Design

All payload lines and echo pointers reference the internal RX buffer owned by `at_core`.

Example:

```
rsp->payload[i] → pointer into ctx->rx_buf
```

No memory is allocated.

---

### 4.2 Lifetime Rules

**Critical Contract:**

> The contents of `at_response_t` are valid only during execution of the command callback.

After:

* Next `feed()` call
* `at_core_reset()`
* Next command execution

All payload pointers may become invalid.

If persistent storage is required, the application must copy data inside the callback.

This mirrors common embedded callback-based driver patterns.

---

## 5. URC Handling Model

URCs may arrive:

* While waiting for command response
* When idle

Routing logic:

1. If `urc_matcher` exists and matches → URC callback
2. If no active command → URC callback
3. Otherwise → treated as payload of active command

This allows deterministic behavior in interleaved modem streams.

---

## 6. Determinism and Constraints

* Fixed queue depth
* Fixed payload capacity
* Fixed echo buffer
* No heap usage
* Bounded execution per feed()

Worst-case behavior:

* Each feed() processes at most the number of complete lines in buffer
* No blocking operations

---

## 7. Error Model

Final result kinds:

* AT_RES_OK
* AT_RES_ERROR
* AT_RES_CME_ERROR
* AT_RES_CMS_ERROR

Timeout handling is external policy.

Recommended improvement:

Add explicit `AT_RES_TIMEOUT` for clarity.

---

## 8. Design Tradeoffs

### Zero Copy vs Safety

Pros:

* Minimal RAM
* High performance
* Deterministic behavior

Cons:

* Strict lifetime discipline required

Chosen for embedded efficiency.

---

### Queue Depth

Pros:

* Simple FIFO behavior
* No dynamic resizing

Cons:

* Fixed concurrency limit

Appropriate for modem command sequencing.

---

## 9. Extension Points

Possible future improvements:

* Explicit timeout result enum
* Payload deep-copy mode (compile-time option)
* Stream-based payload processing
* Event tracing hooks
* Command cancellation API

---

## 10. Intended Usage Pattern

```
at_driver_init()
at_driver_set_urc_handler()

loop:
    at_driver_poll(now_ms)
    feed UART bytes into at_driver_feed()
```

All command result handling occurs inside callbacks.

---

## 11. Summary

This AT stack provides:

* Clean separation of parsing and command lifecycle
* Deterministic execution
* Zero dynamic memory
* Embedded-friendly callback semantics

The system is suitable for modem integration (e.g., SIM7000 class devices) in resource-constrained environments.

---

## 12. Formal State Diagram (at_driver)

```mermaid
stateDiagram-v2
    [*] --> IDLE

    IDLE --> ACTIVE: at_driver_send()

    ACTIVE --> COMPLETE: FINAL received
    ACTIVE --> COMPLETE: Timeout

    COMPLETE --> ACTIVE: Queue not empty
    COMPLETE --> IDLE: Queue empty
```

State Definitions:

* **IDLE**: No active command, queue may be empty or pending.
* **ACTIVE**: A command has been transmitted and driver is waiting for FINAL or timeout.
* **COMPLETE**: Callback executed; transition state before next command.

Internal Flags:

* `waiting == false` → IDLE
* `waiting == true`  → ACTIVE

---

## 13. Parser State Diagram (at_core)

```mermaid
stateDiagram-v2
    [*] --> ACCUMULATING

    ACCUMULATING --> LINE_READY: '
' detected
    LINE_READY --> CLASSIFY

    CLASSIFY --> EMIT_ECHO
    CLASSIFY --> EMIT_FINAL
    CLASSIFY --> EMIT_PAYLOAD

    EMIT_ECHO --> ACCUMULATING
    EMIT_FINAL --> ACCUMULATING
    EMIT_PAYLOAD --> ACCUMULATING
```

Parser Properties:

* Single-pass linear scan
* No backtracking
* Deterministic classification
* Stateless beyond buffer window

---

## 14. Command Execution Sequence Diagram

### 14.1 Normal Command Flow

```mermaid
sequenceDiagram
    participant App
    participant Driver
    participant Core
    participant Transport

    App->>Driver: at_driver_send(AT+X)
    Driver->>Transport: AT+X + CRLF

    Transport-->>Driver: RX bytes
    Driver->>Core: at_core_feed()

    Core-->>Driver: ECHO
    Core-->>Driver: PAYLOAD
    Core-->>Driver: FINAL (OK)

    Driver->>App: callback(response)
```

---

### 14.2 Interleaved URC During Active Command

```mermaid
sequenceDiagram
    participant Modem
    participant Driver
    participant Core
    participant App

    Modem-->>Driver: AT+X echo
    Modem-->>Driver: +CMTI: 1
    Modem-->>Driver: OK

    Driver->>Core: at_core_feed()

    Core-->>Driver: ECHO
    Core-->>Driver: PAYLOAD (+CMTI)

    alt URC matcher matches
        Driver->>App: urc_callback(+CMTI)
    else no match
        Note right of Driver: Stored as command payload
    end

    Core-->>Driver: FINAL
    Driver->>App: command callback
```

---

### 14.3 Timeout Flow

```mermaid
sequenceDiagram
    participant App
    participant Driver

    App->>Driver: at_driver_send(AT+X)
    Note right of Driver: start_time = now

    loop periodic poll
        App->>Driver: at_driver_poll(now)
    end

    Driver->>App: callback(timeout)
```

---

## 15. Deterministic Execution Guarantees

Deterministic Execution Guarantees

* Single active command
* No re-entrancy inside callbacks
* No recursion
* Bounded queue depth
* Bounded payload count
* All transitions explicit and externally clocked

This makes the stack suitable for real-time cooperative schedulers and RTOS integration.
