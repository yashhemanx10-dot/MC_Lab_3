 /* Lab 3: interrupt-based distance measurement + LED pendulum
 *
 * IRQ numbers (verify in datasheet interrupt table):
 *   Port D = 3, Timer1A = 21, Timer3A = 35, Port L = 53
 *
 * Needed in tm4c1294ncpdt_startup_ccs.c:
 *   extern void Timer1A_Handler(void);
 *   extern void PortD_Handler(void);
 *   extern void PortL_Handler(void);
 *   extern void Timer3A_Handler(void);
 * and in the vector table replace IntDefaultHandler on the lines
 *   "GPIO Port D", "Timer 1 subtimer A", "GPIO Port L", "Timer 3 subtimer A"
 * ------------------------------------------------------------------ */

/* ---- shared "whiteboard" (written by ISRs / main) ---- */


#include <stdint.h>
#include <stdio.h>
#include "inc/tm4c1294ncpdt.h"


volatile uint32_t t_start         = 0;       // stopwatch value at echo rising edge
volatile uint32_t echo_ticks      = 0;       // measured echo duration in ticks
volatile uint8_t  new_data        = 0;       // 1 = fresh measurement available
volatile uint32_t bar_delay_ticks = 16000;   // delay before the LED bar (set by main)
volatile uint8_t  led_state       = 0;       // 0 = waiting to switch on, 1 = on

/* ------------------------------------------------------------------
 * GPIO: Port D (ultrasonic) with interrupt on PD1 (echo)
 * ------------------------------------------------------------------ */
void gpio_init(void)
{
    SYSCTL_RCGCGPIO_R |= (1<<3);                       // clock Port D
    while (!(SYSCTL_PRGPIO_R & (1<<3)));

    GPIO_PORTD_AHB_DIR_R |=  (1<<0);                   // PD0 = trigger (out)
    GPIO_PORTD_AHB_DIR_R &= ~(1<<1);                   // PD1 = echo (in)
    GPIO_PORTD_AHB_DEN_R |= (1<<0) | (1<<1);
    GPIO_PORTD_AHB_DATA_R |= (1<<0);                   // trigger idle = high

    GPIO_PORTD_AHB_IS_R  &= ~(1<<1);                   // edge sensitive
    GPIO_PORTD_AHB_IBE_R |=  (1<<1);                   // both edges
    GPIO_PORTD_AHB_ICR_R  =  (1<<1);                   // clear stale flag
    GPIO_PORTD_AHB_IM_R  |=  (1<<1);                   // switch 1: unmask PD1
    NVIC_EN0_R |= (1<<3);                              // switch 2: Port D = IRQ 3
}


 // Timer2 = free-running stopwatch (no interrupt)//

void stopwatch_init(void)
{
    SYSCTL_RCGCTIMER_R |= (1<<2);
    while (!(SYSCTL_PRTIMER_R & (1<<2)));
    TIMER2_CTL_R  &= ~0x01;
    TIMER2_CFG_R   = 0x00;                             // 32-bit
    TIMER2_TAMR_R  = 0x12;                             // periodic, count up
    TIMER2_TAILR_R = 0xFFFFFFFF;
    TIMER2_CTL_R  |= 0x01;
}

 //Timer1A = periodic 60 ms, interrupt triggers the measurement//

void trigger_timer_init(void)
{
    SYSCTL_RCGCTIMER_R |= (1<<1);
    while (!(SYSCTL_PRTIMER_R & (1<<1)));
    TIMER1_CTL_R  &= ~0x01;
    TIMER1_CFG_R   = 0x00;
    TIMER1_TAMR_R  = 0x02;                             // periodic, down
    TIMER1_TAILR_R = 60 * 16000 - 1;                   // 60 ms
    TIMER1_ICR_R   = 0x01;
    TIMER1_IMR_R  |= 0x01;                             // switch 1: timeout interrupt
    NVIC_EN0_R    |= (1<<21);                          // switch 2: Timer1A = IRQ 21
    TIMER1_CTL_R  |= 0x01;                             // start LAST
}


 // Pendulum: PL0 rising edge (left turnaround) + Port M LEDs //

void pendulum_init(void)
{
    SYSCTL_RCGCGPIO_R |= (1<<10) | (1<<11);            // clock Port L, M
    while (!(SYSCTL_PRGPIO_R & ((1<<10)|(1<<11))));

    GPIO_PORTM_DIR_R  = 0xFF;                          // PM7..0 = LEDs
    GPIO_PORTM_DEN_R  = 0xFF;
    GPIO_PORTM_DATA_R = 0x00;

    GPIO_PORTL_DIR_R &= ~(1<<0);                       // PL0 = pendulum signal
    GPIO_PORTL_DEN_R |=  (1<<0);
    GPIO_PORTL_IS_R  &= ~(1<<0);                       // edge
    GPIO_PORTL_IBE_R &= ~(1<<0);                       // single edge
    GPIO_PORTL_IEV_R |=  (1<<0);                       // rising = left point
    GPIO_PORTL_ICR_R  =  (1<<0);
    GPIO_PORTL_IM_R  |=  (1<<0);                       // switch 1
    NVIC_EN1_R |= (1<<(53-32));                        // switch 2: Port L = IRQ 53
}

/* Timer3A = one-shot, used for LED delay and LED on-time */
void ledtimer_init(void)
{
    SYSCTL_RCGCTIMER_R |= (1<<3);
    while (!(SYSCTL_PRTIMER_R & (1<<3)));
    TIMER3_CTL_R  &= ~0x01;
    TIMER3_CFG_R   = 0x00;
    TIMER3_TAMR_R  = 0x01;                             // one-shot, down
    TIMER3_ICR_R   = 0x01;
    TIMER3_IMR_R  |= 0x01;                             // switch 1
    NVIC_EN1_R    |= (1<<(35-32));                     // switch 2: Timer3A = IRQ 35
}


 // ISRs (short, no printf, no function calls) //
 
void Timer1A_Handler(void)                             // every 60 ms
{
    TIMER1_ICR_R = 0x01;                               // clear flag FIRST
    GPIO_PORTD_AHB_DATA_R |=  (1<<0);                  // make sure it is high (recovers a stalled cycle)
    GPIO_PORTD_AHB_DATA_R &= ~(1<<0);                  // falling edge = start measurement
}

void PortD_Handler(void)                               // echo edge
{
    GPIO_PORTD_AHB_ICR_R = (1<<1);                     // clear flag FIRST
    if (GPIO_PORTD_AHB_DATA_R & (1<<1)) {              // PD1 high -> rising edge
        t_start = TIMER2_TAV_R;
    } else {                                           // PD1 low -> falling edge
        echo_ticks = TIMER2_TAV_R - t_start;
        new_data = 1;
        GPIO_PORTD_AHB_DATA_R |= (1<<0);               // trigger back to idle high
    }
}

void PortL_Handler(void)                               // pendulum at left point
{
    GPIO_PORTL_ICR_R = (1<<0);                         // clear flag FIRST
    GPIO_PORTM_DATA_R = 0x00;
    led_state = 0;
    TIMER3_CTL_R  &= ~0x01;                            // stop in case still running
    TIMER3_TAILR_R = bar_delay_ticks - 1;
    TIMER3_ICR_R   = 0x01;
    TIMER3_CTL_R  |= 0x01;                             // start the delay
}

void Timer3A_Handler(void)
{
    TIMER3_ICR_R = 0x01;                               // clear flag FIRST
    if (led_state == 0) {                              // delay over -> LEDs on
        GPIO_PORTM_DATA_R = 0xFF;
        led_state = 1;
        TIMER3_TAILR_R = 16000 - 1;                    // 1 ms on-time
        TIMER3_CTL_R  |= 0x01;                         // re-arm one-shot
    } else {                                           // on-time over -> LEDs off
        GPIO_PORTM_DATA_R = 0x00;
        led_state = 0;
    }
}

/* ------------------------------------------------------------------
 * main: slow work only (maths + printf)
 * ------------------------------------------------------------------ */
int main(void)
{
    gpio_init();
    stopwatch_init();
    pendulum_init();
    ledtimer_init();
    trigger_timer_init();                              // LAST: starts firing immediately

    while (1)
    {
        if (new_data)
        {
            new_data = 0;
            uint32_t mm = (echo_ticks / 16) * 330 / 2000;   // one-way distance in mm
            if (mm > 1000) mm = 1000;                        // cap at 1 m for the display
            bar_delay_ticks = mm * 640 + 16;                 // 1 mm = 40 us = 640 ticks
            printf("Distance: %3d.%d cm\n", (int)(mm/10), (int)(mm%10));
        }
    }
}
