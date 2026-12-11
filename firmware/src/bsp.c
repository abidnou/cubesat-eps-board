/* bsp.c - small register-level drivers (CMSIS only, no HAL): clock, GPIO, SysTick, I2C1, USART2, ADC1, CAN1 */
#include "board.h"

static volatile uint32_t s_ms;
void SysTick_Handler(void) { s_ms++; }
uint32_t millis(void) { return s_ms; }

/* mode: 0 input, 1 output, 2 alternate function, 3 analog */
static void gpio_mode(GPIO_TypeDef *p, uint32_t pin, uint32_t mode, uint32_t af)
{
    p->MODER = (p->MODER & ~(3U << (pin * 2))) | (mode << (pin * 2));
    if (mode == 2U) {
        volatile uint32_t *afr = &p->AFR[pin >> 3];
        *afr = (*afr & ~(0xFU << ((pin & 7U) * 4))) | (af << ((pin & 7U) * 4));
    }
}
void pin_set(GPIO_TypeDef *p, uint32_t pin, bool on) { p->BSRR = on ? (1U << pin) : (1U << (pin + 16U)); }
bool pin_get(GPIO_TypeDef *p, uint32_t pin)          { return (p->IDR >> pin) & 1U; }

void watchdog_kick(void) { GPIOB->ODR ^= (1U << 15); }   /* MAX6369 WDI: any edge restarts its 1 s timer */

void bsp_init(void)
{
    /* 16 MHz internal oscillator, no PLL */
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) { }
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_LATENCY_0WS;
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) { }
    SystemCoreClock = SYSCLK_HZ;
    SysTick_Config(SYSCLK_HZ / 1000U);                       /* 1 ms tick */

    RCC->AHB2ENR  |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_ADCEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN | RCC_APB1ENR1_I2C1EN | RCC_APB1ENR1_CAN1EN;
    RCC->CCIPR = (RCC->CCIPR & ~(RCC_CCIPR_USART2SEL | RCC_CCIPR_I2C1SEL))
               | RCC_CCIPR_USART2SEL_1 | RCC_CCIPR_I2C1SEL_1;       /* HSI16 for USART2 and I2C1 */

    /* every switched bus starts OFF (the pull-down resistors already guarantee it in hardware) */
    const struct { GPIO_TypeDef *p; uint32_t n; } outs[] = {
        { OUT_EN_3V3BUS }, { OUT_EN_5V }, { OUT_EN_5VBUS }, { OUT_EN_VBATBUS }, { OUT_HEATER },
        { OUT_CHG_DIS }, { OUT_LED_HB }, { OUT_LED_FLT }, { OUT_CAN_SHDN }, { OUT_WDI } };
    for (unsigned i = 0; i < sizeof outs / sizeof outs[0]; i++) { pin_set(outs[i].p, outs[i].n, false); gpio_mode(outs[i].p, outs[i].n, 1, 0); }
    gpio_mode(IN_CHG_STAT, 0, 0); gpio_mode(IN_CHG_FAULT, 0, 0); gpio_mode(IN_FLT_5V, 0, 0); gpio_mode(IN_INA_CRIT, 0, 0);

    /* I2C1 100 kHz on PB6/PB7 (external 10k pull-ups on the INA boards are not needed: 4k7 on the bus) */
    gpio_mode(GPIOB, 6, 2, 4); gpio_mode(GPIOB, 7, 2, 4);
    GPIOB->OTYPER |= (1U << 6) | (1U << 7);
    GPIOB->PUPDR = (GPIOB->PUPDR & ~((3U << 12) | (3U << 14))) | (1U << 12) | (1U << 14);
    I2C1->TIMINGR = 0x00303D5BU;                             /* 100 kHz from 16 MHz (STM32CubeMX value) */
    I2C1->CR1 = I2C_CR1_PE;

    /* USART2 115200 8N1 on PA2/PA3 */
    gpio_mode(GPIOA, 2, 2, 7); gpio_mode(GPIOA, 3, 2, 7);
    USART2->BRR = (SYSCLK_HZ + 115200U / 2U) / 115200U;
    USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;

    /* ADC1: PA0 (IN5) and PA1 (IN6) analog, synchronous clock HCLK/1, calibrate, enable */
    gpio_mode(GPIOA, 0, 3, 0); gpio_mode(GPIOA, 1, 3, 0);
    ADC1_COMMON->CCR = (ADC1_COMMON->CCR & ~ADC_CCR_CKMODE) | ADC_CCR_CKMODE_0;
    ADC1->CR &= ~ADC_CR_DEEPPWD;
    ADC1->CR |= ADC_CR_ADVREGEN;
    for (volatile uint32_t i = 0; i < 2000U; i++) { }       /* > 20 us regulator start-up */
    ADC1->CR |= ADC_CR_ADCAL;
    while (ADC1->CR & ADC_CR_ADCAL) { }
    ADC1->SMPR1 = (7U << ADC_SMPR1_SMP5_Pos) | (7U << ADC_SMPR1_SMP6_Pos);   /* 640.5 cycles: high-impedance dividers */
    ADC1->ISR = ADC_ISR_ADRDY;
    ADC1->CR |= ADC_CR_ADEN;
    while (!(ADC1->ISR & ADC_ISR_ADRDY)) { }

    /* CAN1 on PA11/PA12, 500 kbit/s: 16 MHz / 2 = 8 MHz, 16 time quanta (13 + 2 + 1), sample point 87.5 % */
    gpio_mode(GPIOA, 11, 2, 9); gpio_mode(GPIOA, 12, 2, 9);
    CAN1->MCR = CAN_MCR_INRQ | CAN_MCR_NART;                  /* init mode, no automatic retransmission */
    while (!(CAN1->MSR & CAN_MSR_INAK)) { }
    CAN1->BTR = (1U << CAN_BTR_TS2_Pos) | (12U << CAN_BTR_TS1_Pos) | (1U << CAN_BTR_BRP_Pos);
    CAN1->MCR &= ~CAN_MCR_INRQ;
}

/* ---------------- I2C (blocking) ---------------- */
static int i2c_wait(uint32_t flag)
{
    for (uint32_t t = 0; t < 100000U; t++) {
        uint32_t isr = I2C1->ISR;
        if (isr & I2C_ISR_NACKF) { I2C1->ICR = I2C_ICR_NACKCF | I2C_ICR_STOPCF; return -1; }
        if (isr & flag) return 0;
    }
    return -2;
}
int i2c_write16(uint8_t addr, uint8_t reg, uint16_t val)
{
    const uint8_t b[3] = { reg, (uint8_t)(val >> 8), (uint8_t)val };
    I2C1->CR2 = ((uint32_t)addr << 1) | (3U << I2C_CR2_NBYTES_Pos) | I2C_CR2_AUTOEND | I2C_CR2_START;
    for (int i = 0; i < 3; i++) { if (i2c_wait(I2C_ISR_TXIS)) return -1; I2C1->TXDR = b[i]; }
    if (i2c_wait(I2C_ISR_STOPF)) return -1;
    I2C1->ICR = I2C_ICR_STOPCF;
    return 0;
}
int i2c_read16(uint8_t addr, uint8_t reg, uint16_t *val)
{
    I2C1->CR2 = ((uint32_t)addr << 1) | (1U << I2C_CR2_NBYTES_Pos) | I2C_CR2_START;
    if (i2c_wait(I2C_ISR_TXIS)) return -1;
    I2C1->TXDR = reg;
    if (i2c_wait(I2C_ISR_TC)) return -1;
    I2C1->CR2 = ((uint32_t)addr << 1) | I2C_CR2_RD_WRN | (2U << I2C_CR2_NBYTES_Pos) | I2C_CR2_AUTOEND | I2C_CR2_START;
    if (i2c_wait(I2C_ISR_RXNE)) return -1;
    uint8_t hi = (uint8_t)I2C1->RXDR;
    if (i2c_wait(I2C_ISR_RXNE)) return -1;
    uint8_t lo = (uint8_t)I2C1->RXDR;
    if (i2c_wait(I2C_ISR_STOPF)) return -1;
    I2C1->ICR = I2C_ICR_STOPCF;
    *val = (uint16_t)((hi << 8) | lo);
    return 0;
}

/* ---------------- UART ---------------- */
void uart_puts(const char *s)
{
    while (*s) { while (!(USART2->ISR & USART_ISR_TXE)) { } USART2->TDR = (uint8_t)*s++; }
}
int uart_getc(void)
{
    if (USART2->ISR & USART_ISR_ORE) USART2->ICR = USART_ICR_ORECF;
    return (USART2->ISR & USART_ISR_RXNE) ? (int)(USART2->RDR & 0xFFU) : -1;
}

/* ---------------- ADC: one conversion, result in mV (VDDA = 3.3 V) ---------------- */
uint16_t adc_read_mv(uint32_t channel)
{
    ADC1->SQR1 = channel << ADC_SQR1_SQ1_Pos;                 /* sequence length 1 */
    ADC1->CR |= ADC_CR_ADSTART;
    while (!(ADC1->ISR & ADC_ISR_EOC)) { }
    return (uint16_t)((ADC1->DR * 3300U) / 4095U);
}

/* ---------------- CAN: standard-ID frame, mailbox 0 ---------------- */
void can_send(uint32_t id, const uint8_t *data, uint8_t len)
{
    if (!(CAN1->TSR & CAN_TSR_TME0)) return;                 /* mailbox busy: drop (telemetry is periodic) */
    uint32_t lo = 0, hi = 0;
    for (uint8_t i = 0; i < len && i < 8; i++) {
        if (i < 4) lo |= (uint32_t)data[i] << (8 * i); else hi |= (uint32_t)data[i] << (8 * (i - 4));
    }
    CAN1->sTxMailBox[0].TDTR = len;
    CAN1->sTxMailBox[0].TDLR = lo;
    CAN1->sTxMailBox[0].TDHR = hi;
    CAN1->sTxMailBox[0].TIR  = (id << CAN_TI0R_STID_Pos) | CAN_TI0R_TXRQ;
}
