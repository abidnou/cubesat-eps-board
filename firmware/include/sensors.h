#ifndef SENSORS_H
#define SENSORS_H
#include <stdint.h>

typedef struct {
    uint16_t vbat_mv, vbat_adc_mv;      /* battery voltage (INA226) and its ADC backup */
    int16_t  ibat_ma;                   /* battery discharge current */
    uint16_t vsolar_mv, v3v3_mv, v5v_mv;
    int16_t  isolar_ma, i3v3_ma, i5v_ma;
    int16_t  tbat_c10;                  /* battery temperature in 0.1 degC */
} telemetry_t;

int sensors_init(void);
int sensors_read(telemetry_t *t);
#endif
