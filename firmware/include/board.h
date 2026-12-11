/* board.h - CubeSat EPS v1.0 pin map (STM32L431CCT6) and the small driver API used by main.c
 *
 *  Signal        Pin   Use
 *  ------------  ----  -------------------------------------------------
 *  NTC_MCU       PA0   ADC1_IN5  battery temperature (10k NTC, 10k pull-up)
 *  ADC_VBAT      PA1   ADC1_IN6  battery voltage / 2 (backup of the INA226)
 *  UART_TX/RX    PA2/3 USART2    debug console 115200 8N1 (J10)
 *  EN_3V3BUS     PA4   out       3V3 bus load switch (TPS22917)
 *  EN_5V         PA5   out       5 V converter (TPS63000)
 *  EN_5VBUS      PA6   out       5V bus switch (TPS2065C)
 *  EN_VBATBUS    PA7   out       battery bus load switch (TPS22917)
 *  HEATER_ON     PA8   out       battery heater MOSFET
 *  CAN_RX/TX     PA11/12 CAN1    satellite CAN bus 500 kbit/s
 *  CHG_DIS       PB0   out       1 = stop the solar charger
 *  CHG_STAT      PB3   in        0 = charging           (LT3652 ~CHRG)
 *  CHG_FAULT     PB4   in        0 = charger fault      (LT3652 ~FAULT)
 *  FLT_5V        PB5   in        0 = 5V bus over-current (TPS2065C ~FLT)
 *  SCL/SDA       PB6/7 I2C1      INA226 @0x40 (battery), INA3221 @0x41 (solar, 3V3 bus, 5V bus)
 *  INA_ALERT     PB8   in        INA226 alert
 *  INA_CRIT      PB9   in        INA3221 critical alert (bus over-current)
 *  LED_HB/FLT    PB12/13 out     green heartbeat / red fault
 *  CAN_SHDN      PB14  out       1 = CAN transceiver off
 *  WDI           PB15  out       external watchdog kick (MAX6369, 1 s timeout)
 */
#ifndef BOARD_H
#define BOARD_H
#include "stm32l4xx.h"
#include <stdint.h>
#include <stdbool.h>

#define SYSCLK_HZ 16000000UL

/* outputs: (port, pin) */
#define OUT_EN_3V3BUS   GPIOA, 4
#define OUT_EN_5V       GPIOA, 5
#define OUT_EN_5VBUS    GPIOA, 6
#define OUT_EN_VBATBUS  GPIOA, 7
#define OUT_HEATER      GPIOA, 8
#define OUT_CHG_DIS     GPIOB, 0
#define OUT_LED_HB      GPIOB, 12
#define OUT_LED_FLT     GPIOB, 13
#define OUT_CAN_SHDN    GPIOB, 14
#define OUT_WDI         GPIOB, 15
/* inputs */
#define IN_CHG_STAT     GPIOB, 3
#define IN_CHG_FAULT    GPIOB, 4
#define IN_FLT_5V       GPIOB, 5
#define IN_INA_CRIT     GPIOB, 9

void     bsp_init(void);
uint32_t millis(void);
void     pin_set(GPIO_TypeDef *port, uint32_t pin, bool on);
bool     pin_get(GPIO_TypeDef *port, uint32_t pin);
void     watchdog_kick(void);

int      i2c_write16(uint8_t addr, uint8_t reg, uint16_t val);    /* 0 = OK */
int      i2c_read16(uint8_t addr, uint8_t reg, uint16_t *val);

void     uart_puts(const char *s);
int      uart_getc(void);                                         /* -1 if nothing received */

uint16_t adc_read_mv(uint32_t channel);                           /* millivolts at the pin */

void     can_send(uint32_t id, const uint8_t *data, uint8_t len);
#endif
