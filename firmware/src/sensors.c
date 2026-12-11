/* sensors.c - INA226 (battery) and INA3221 (solar, 3V3 bus, 5V bus) + NTC temperature */
#include <math.h>
#include "board.h"
#include "sensors.h"

#define INA226_ADDR   0x40
#define INA3221_ADDR  0x41

/* INA226: 20 mOhm shunt, current LSB 1 mA -> CAL = 0.00512 / (0.001 * 0.020) = 256 */
int sensors_init(void)
{
    int err = 0;
    err |= i2c_write16(INA226_ADDR, 0x00, 0x4527);     /* 16 averages, 1.1 ms conversions, continuous */
    err |= i2c_write16(INA226_ADDR, 0x05, 256);        /* calibration */
    err |= i2c_write16(INA3221_ADDR, 0x00, 0x7527);    /* 3 channels, 16 averages, continuous */
    /* critical alert limits (shunt voltage, LSB 40 uV, value << 3): 3V3 bus 1.2 A, 5V bus 1.0 A on 50 mOhm */
    err |= i2c_write16(INA3221_ADDR, 0x09, (uint16_t)((1200 * 50 / 40) << 3));
    err |= i2c_write16(INA3221_ADDR, 0x0B, (uint16_t)((1000 * 50 / 40) << 3));
    return err;
}

static int16_t s16(uint16_t v) { return (int16_t)v; }

int sensors_read(telemetry_t *t)
{
    uint16_t v;
    int err = 0;
    /* battery: bus voltage LSB 1.25 mV, current LSB 1 mA (from the calibration above) */
    err |= i2c_read16(INA226_ADDR, 0x02, &v); t->vbat_mv = (uint16_t)((v * 5U) / 4U);
    err |= i2c_read16(INA226_ADDR, 0x04, &v); t->ibat_ma = s16(v);
    /* INA3221: shunt LSB 40 uV (value >> 3), bus LSB 8 mV (value >> 3); 50 mOhm shunts -> mA = uV / 50 */
    int16_t *cur[3] = { &t->isolar_ma, &t->i3v3_ma, &t->i5v_ma };
    uint16_t *vol[3] = { &t->vsolar_mv, &t->v3v3_mv, &t->v5v_mv };
    for (int ch = 0; ch < 3; ch++) {
        err |= i2c_read16(INA3221_ADDR, (uint8_t)(0x01 + 2 * ch), &v); *cur[ch] = (int16_t)((s16(v) >> 3) * 40 / 50);
        err |= i2c_read16(INA3221_ADDR, (uint8_t)(0x02 + 2 * ch), &v); *vol[ch] = (uint16_t)((s16(v) >> 3) * 8);
    }
    /* backup battery voltage from the ADC divider (1/2), used if the INA226 does not answer */
    t->vbat_adc_mv = (uint16_t)(adc_read_mv(6) * 2U);
    /* battery NTC 10k (B = 3380) with a 10k pull-up to 3.3 V */
    float vn = (float)adc_read_mv(5);
    float r  = 10000.0f * vn / (3300.0f - vn + 0.1f);
    t->tbat_c10 = (int16_t)(10.0f * (1.0f / (1.0f / 298.15f + logf(r / 10000.0f) / 3380.0f) - 273.15f));
    return err;
}
