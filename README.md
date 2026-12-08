# Lab 3: Interrupt-Driven Distance Measurement and LED Pendulum

Microcontroller Lab, HAW Hamburg (TM4C1294 Tiva board, Code Composer Studio)

## Overview
This lab reimplements the ultrasonic distance measurement and LED pendulum display from Lab 2 **without busy-waiting or polling**. All timing and edge detection is handled by the Nested Vectored Interrupt Controller (NVIC) and interrupt service routines (ISRs). `main` only does the slow work (calculation and printing).

## How it works
| Interrupt | Trigger | Purpose |
|---|---|---|
| **Timer1A** (periodic, 60 ms) | Timeout | Pulls the sensor trigger (PD0) low to start a measurement |
| **GPIO Port D, PD1** | Both edges of the echo | Rising edge: stores the Timer2 stopwatch value. Falling edge: computes the echo duration and sets a `new_data` flag |
| **GPIO Port L, PL0** | Rising edge (pendulum at left point) | Starts Timer3 with a delay based on the measured distance |
| **Timer3A** (one-shot) | Timeout | Switches the LEDs on for a short time, then off |

Timer2 runs freely as a stopwatch (no interrupt). Results are shared with `main` through `volatile` global variables, and the distance is calculated as `distance = echo time × speed of sound / 2`.

## Pendulum display
The LED column flashes for 1 to 2 ms at a fixed delay after each left turnaround of the pendulum. Because the pendulum is in the same position at that moment, the flash appears as a steady vertical bar. The delay grows with the measured distance, so the bar's horizontal position shows the distance.

## ISR setup
For each interrupt: configure the source and unmask it (`IM`/`IMR`), enable it in the NVIC, write the ISR (clearing the flag first), and register the handler in the vector table of `tm4c1294ncpdt_startup_ccs.c` (with an `extern` declaration).

## Note on `printf` and the pendulum display
Printing the distance with `printf` while the pendulum is running can make the LED bar flicker or flash unevenly. In a debug session, `printf` output goes through the debugger and can stall the CPU for a moment. If that stall happens while the LEDs are on, or close to the pendulum's turnaround point, the LED switch-off and the flash timing are delayed. Commenting out the `printf` line removes these stalls, so the LED timing is no longer disturbed and the bar looks steadier. For the pendulum demo, leave the print disabled, or print only occasionally, and read the value in the debugger's Watch window instead.
