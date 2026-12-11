/* main.c - CubeSat EPS housekeeping firmware (simple super-loop, no RTOS)
 *
 * Every second:  read all sensors -> apply the protection rules -> print + send telemetry on CAN.
 * Rules:
 *   1. Battery low  : < 3.40 V shed 5V and VBAT buses, < 3.20 V also shed the 3V3 bus. Restore above 3.70 V.
 *   2. Over-current : INA3221 critical alert or TPS2065C fault -> bus OFF, retry after 10 s (max 3 times).
 *   3. Heater       : battery < 0 degC -> heater ON, > 5 degC -> OFF (never below 3.50 V).
 *   4. Watchdog     : external MAX6369 kicked every loop; a hung firmware resets the MCU within 1 s.
 * Console (115200 8N1): "status", "on 3v3|5v|vbat", "off 3v3|5v|vbat", "charge on|off", "help".
 */
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "sensors.h"

enum { BUS_3V3, BUS_5V, BUS_VBAT, NBUS };
static const char *bus_name[NBUS] = { "3v3", "5v", "vbat" };
static bool     bus_wanted[NBUS] = { true, true, true };     /* what the satellite asked for */
static bool     bus_on[NBUS];                                /* what is really switched on */
static uint8_t  bus_trips[NBUS];
static uint32_t bus_retry_at[NBUS];
static bool     low_batt_5v, low_batt_3v3, heater_on, charge_off;
static telemetry_t tm;

static void bus_apply(int b, bool on)
{
    bus_on[b] = on;
    if (b == BUS_3V3) pin_set(OUT_EN_3V3BUS, on);
    if (b == BUS_VBAT) pin_set(OUT_EN_VBATBUS, on);
    if (b == BUS_5V) {                                     /* converter first, then the switch */
        pin_set(OUT_EN_5V, on);
        for (volatile int i = 0; on && i < 20000; i++) { }  /* ~5 ms soft-start */
        pin_set(OUT_EN_5VBUS, on);
    }
}

static void protect(uint32_t now)
{
    uint16_t vbat = tm.vbat_mv ? tm.vbat_mv : tm.vbat_adc_mv;    /* fall back to the ADC if the INA226 fails */

    /* 1. load shedding with hysteresis */
    if (vbat < 3400) low_batt_5v = true;
    if (vbat < 3200) low_batt_3v3 = true;
    if (vbat > 3700) low_batt_5v = low_batt_3v3 = false;

    /* 2. over-current trips (latching current limiter behaviour, done in firmware) */
    bool trip[NBUS] = { !pin_get(IN_INA_CRIT) && bus_on[BUS_3V3], !pin_get(IN_FLT_5V) && bus_on[BUS_5V], false };
    for (int b = 0; b < NBUS; b++) {
        if (trip[b]) {
            bus_apply(b, false); bus_trips[b]++; bus_retry_at[b] = now + 10000U;
            printf("! %s bus over-current, trip %u\r\n", bus_name[b], bus_trips[b]);
        }
        bool allowed = bus_wanted[b] && bus_trips[b] < 3 && now >= bus_retry_at[b]
                    && !(b == BUS_3V3 ? low_batt_3v3 : low_batt_5v);
        if (allowed != bus_on[b]) bus_apply(b, allowed);
    }

    /* 3. battery heater */
    if (tm.tbat_c10 < 0 && vbat > 3500) heater_on = true;
    if (tm.tbat_c10 > 50 || vbat < 3500) heater_on = false;
    pin_set(OUT_HEATER, heater_on);
    pin_set(OUT_CHG_DIS, charge_off);

    bool fault = low_batt_5v || bus_trips[0] || bus_trips[1] || !pin_get(IN_CHG_FAULT);
    pin_set(OUT_LED_FLT, fault);
}

static void report(uint32_t now)
{
    printf("t=%lus VBAT=%umV IBAT=%dmA Tbat=%d.%dC | SOLAR %umV %dmA | 3V3 %umV %dmA %s | 5V %umV %dmA %s | VBATbus %s | "
           "heater %s, charger %s%s\r\n",
           (unsigned long)(now / 1000U), tm.vbat_mv, tm.ibat_ma, tm.tbat_c10 / 10, (tm.tbat_c10 < 0 ? -tm.tbat_c10 : tm.tbat_c10) % 10,
           tm.vsolar_mv, tm.isolar_ma, tm.v3v3_mv, tm.i3v3_ma, bus_on[BUS_3V3] ? "ON" : "off",
           tm.v5v_mv, tm.i5v_ma, bus_on[BUS_5V] ? "ON" : "off", bus_on[BUS_VBAT] ? "ON" : "off",
           heater_on ? "ON" : "off", charge_off ? "disabled" : (!pin_get(IN_CHG_STAT) ? "charging" : "idle"),
           !pin_get(IN_CHG_FAULT) ? " FAULT" : "");

    /* CAN housekeeping: 0x100 battery, 0x101 currents (little-endian) */
    uint8_t f = (uint8_t)(bus_on[0] | bus_on[1] << 1 | bus_on[2] << 2 | heater_on << 3 | low_batt_5v << 4 | low_batt_3v3 << 5);
    uint8_t a[8] = { (uint8_t)tm.vbat_mv, (uint8_t)(tm.vbat_mv >> 8), (uint8_t)tm.ibat_ma, (uint8_t)(tm.ibat_ma >> 8),
                     (uint8_t)tm.tbat_c10, (uint8_t)(tm.tbat_c10 >> 8), f, (uint8_t)(bus_trips[0] + bus_trips[1]) };
    uint8_t c[6] = { (uint8_t)tm.isolar_ma, (uint8_t)(tm.isolar_ma >> 8), (uint8_t)tm.i3v3_ma, (uint8_t)(tm.i3v3_ma >> 8),
                     (uint8_t)tm.i5v_ma, (uint8_t)(tm.i5v_ma >> 8) };
    can_send(0x100, a, 8);
    can_send(0x101, c, 6);
}

static void command(char *line)
{
    char arg[8] = "";
    if (sscanf(line, "on %7s", arg) == 1 || sscanf(line, "off %7s", arg) == 1) {
        for (int b = 0; b < NBUS; b++) {
            if (strcmp(arg, bus_name[b]) == 0) {
                bus_wanted[b] = (line[1] == 'n');
                bus_trips[b] = 0; bus_retry_at[b] = 0;            /* a manual command also resets the trip counter */
                printf("%s bus %s\r\n", bus_name[b], bus_wanted[b] ? "requested ON" : "OFF");
                return;
            }
        }
    }
    if (strcmp(line, "charge on") == 0)  { charge_off = false; printf("charger enabled\r\n"); return; }
    if (strcmp(line, "charge off") == 0) { charge_off = true;  printf("charger disabled\r\n"); return; }
    if (strcmp(line, "status") == 0) { report(millis()); return; }
    printf("commands: status | on 3v3|5v|vbat | off 3v3|5v|vbat | charge on|off\r\n");
}

int _write(int fd, const char *buf, int len)                  /* printf -> UART */
{
    (void)fd;
    char tmp[2] = { 0, 0 };
    for (int i = 0; i < len; i++) { tmp[0] = buf[i]; uart_puts(tmp); }
    return len;
}

int main(void)
{
    bsp_init();
    printf("\r\nCubeSat EPS v1.0 - housekeeping firmware\r\n");
    if (sensors_init()) printf("! sensor init error (check I2C)\r\n");

    char line[32]; unsigned n = 0;
    uint32_t next = 0;
    for (;;) {
        uint32_t now = millis();
        if ((int32_t)(now - next) >= 0) {
            next = now + 1000U;
            if (sensors_read(&tm)) printf("! sensor read error\r\n");
            protect(now);
            report(now);
            pin_set(OUT_LED_HB, !pin_get(OUT_LED_HB));
        }
        int c = uart_getc();
        if (c == '\r' || c == '\n') { if (n) { line[n] = 0; command(line); n = 0; } }
        else if (c > 0 && n < sizeof line - 1) line[n++] = (char)c;

        static uint32_t last_kick;
        if (now - last_kick >= 200U) { watchdog_kick(); last_kick = now; }
    }
}
