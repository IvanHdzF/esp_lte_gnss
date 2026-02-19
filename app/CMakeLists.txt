cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(blink)
target_sources(app PRIVATE 
                src/main.c
                sim7000g/sim7000g.c
                sim7000g/at_core.c
                uart_irq/uart_irq.c
)
target_include_directories(app PRIVATE include)