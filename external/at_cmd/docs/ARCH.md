# AT Subsystem Architecture

## Overview

This AT subsystem is designed to be:

* Fully portable
* RTOS-agnostic
* Transport-agnostic
* Zero-heap
* Deterministic
* Safe under asynchronous URCs
* Capable of multi-command management

The architecture separates parsing, command lifecycle, and transport.

---

## Layered Design

```
+--------------------------------------------------+
| Application Layer                                |
| (SIM7000, BG95, WiFi, sensor-specific logic)     |
+--------------------------------------------------+
| AT Driver Layer                                  |
| - Command queue                                  |
| - Timeout handling                               |
| - URC dispatch                                   |
| - Completion notification                        |
+--------------------------------------------------+
| AT Core Layer                                    |
| - Line parser                                    |
| - Echo detection                                 |
| - Payload classification                         |
| - Final result detection                         |
| - Zero transport knowledge                       |
+--------------------------------------------------+
| Transport Layer                                  |
| - UART / SPI / USB CDC                           |
| - DMA / IRQ handling                             |
| - Platform-specific I/O                          |
+--------------------------------------------------+
```

---

## 1️⃣ AT Core

### Responsibilities

* Incrementally parse incoming bytes
* Split lines
* Classify:

  * Echo
  * Payload
  * Final result
* Detect command completion
* Provide parsed response structure

### Must NOT:

* Send commands
* Handle timeouts
* Manage queues
* Use semaphores
* Log
* Know RTOS
* Know specific modem

### Deterministic Guarantees

* Zero heap
* Fixed memory
* No blocking
* No OS calls

---

## 2️⃣ AT Driver

### Responsibilities

* Maintain command queue
* Ensure only one active command at a time
* Send command via transport
* Feed received bytes into AT Core
* Handle timeout logic
* Dispatch URCs
* Signal completion to application

### Owns:

* Timeout timer logic
* Optional RTOS integration
* Optional synchronization primitives

### Must NOT:

* Parse AT lines directly
* Perform string matching for AT logic
* Be modem-specific

---

## 3️⃣ Application Layer

This layer:

* Implements modem-specific logic
* Parses payload lines
* Handles URCs
* Builds high-level APIs (e.g. `sim7000_get_gnss()`)

Example:

```
sim7000.c
bg95.c
wifi_module.c
```

---

## 4️⃣ Transport Layer

Responsible for:

* Writing raw bytes
* Delivering received bytes
* ISR / DMA integration
* Platform binding

AT subsystem only interacts via:

```
int transport_write(const uint8_t *data, size_t len);
```

and

```
at_feed(...)
```

---

## Command Lifecycle

1. Driver enqueues command
2. If idle → send command
3. Driver waits
4. Incoming bytes → feed into core
5. Core emits:

   * Payload lines
   * Final result
6. Driver:

   * Completes command
   * Dispatches URCs
   * Sends next command

---

## URC Handling Model

URCs are:

* Lines not associated with current command
* Asynchronous
* Routed by driver to registered callback

Driver guarantees:

* URCs never corrupt active command
* URCs can be handled immediately or deferred

---

## Concurrency Model

### Single-threaded polling mode:

* Driver called from main loop

### RTOS mode:

* Transport ISR pushes bytes
* Driver processes in task
* Semaphore/event flag signals completion

Core remains identical in both modes.

---

## Design Principles

* Strict layer separation
* No upward dependency
* No heap allocation
* Deterministic behavior
* No hidden blocking
* Platform isolation
* Modem isolation

---

## File Structure

```
/at/
    at_core.h
    at_core.c
    at_driver.h
    at_driver.c
    ARCHITECTURE.md

/modem/
    sim7000.c
    sim7000.h

/transport/
    uart_zephyr.c
    uart_stm32.c
```

---

## Future Extensions

* Optional compile-time URC classification hook
* Streaming line callback
* Ring-buffer support
* Command cancellation
* Retry policy
* Priority queue

---

## Summary

The AT subsystem is:

* Cleanly layered
* Highly portable
* Production-ready
* RTOS-safe
* Deterministic
