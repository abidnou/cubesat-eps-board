# CubeSat 1U EPS: Electrical Power System board

*Nour Abid, 2026. KiCad 7, 4-layer PCB, STM32 firmware in C.*

This is a power board for a 1U CubeSat. It does four jobs:

- takes the energy from **two solar panels** and charges a **1S Li-ion battery** with an MPPT-style charger;
- produces **3V3 and 5V**, and distributes **three switchable power buses** (3V3, 5V, raw battery) to the rest of the satellite through the standard **PC/104** stack connector;
- measures every voltage and current, and protects the buses against **over-current** and the battery against **deep discharge** and **cold**;
- reports housekeeping telemetry on **CAN** and on a debug UART.

![EPS board](images/board_3d.png)

## Specifications

| Item | Value |
|---|---|
| Form factor | PC/104 CubeSat card, 90.17 × 95.89 mm, 4 M3 stack holes, 2 × 52-pin H1/H2 stack connectors |
| Solar input | 2 panel inputs, diode OR-ed (SS34), 5 to 20 V. Input-voltage regulation set to 6.5 V (MPP of a 3-cell triple-junction string) |
| Charger | LT3652, 1.0 A, float **4.10 V** (derated from 4.20 V for cycle life), C/10 termination, NTC charge window |
| Battery | 1S2P Li-ion (e.g. 2 × 18650 with protection PCB), 2.5 A resettable fuse, 2 NTCs (charger + MCU) |
| Kill switches | Remove-Before-Flight pin + deployment switch: either one closed = satellite OFF (P-MOSFET in the main path) |
| 3V3 rail | TPS63001 buck-boost, always on (powers the MCU and sensors) |
| 5V rail | TPS63000 buck-boost, enabled by the MCU |
| Switched buses | 3V3 bus (TPS22917), 5V bus (TPS2065C, hardware current limit), VBAT bus (TPS22917). All OFF at power-up |
| Telemetry | INA226 (battery V/I), INA3221 (solar, 3V3 bus, 5V bus), backup battery voltage on the ADC, battery temperature |
| MCU | STM32L431 (Cortex-M4F, 80 MHz max, low power). External watchdog MAX6369 (1 s) |
| Interfaces | CAN 500 kbit/s (TCAN330) on H1, satellite I2C on H1, debug UART + SWD headers |
| PCB | 4 layers: **F.Cu signal / In1 solid GND / In2 signal / B.Cu signal + GND pour**, 0.2 mm tracks, power nets 0.4 mm |

## Design highlights (what a reviewer should look at)

- **Fail-safe charging:** the charger runs even if the MCU is dead. It has its own pull-up on `SHDN`, and the MCU can only *disable* it. The battery is always recharged by the sun.
- **Everything starts OFF:** every bus enable has a pull-down resistor, so a reset or a firmware bug never powers a payload by accident.
- **Redundant measurements:** the battery voltage is read by the INA226 *and* by an ADC divider. The protection logic falls back to the ADC if the I2C sensor fails.
- **Latching current limiter behaviour:** a bus that trips is switched off and retried 10 s later, at most 3 times, as on real satellite power systems.
- **Load shedding:** below 3.40 V the 5V and VBAT buses are shed, below 3.20 V also the 3V3 bus. They come back above 3.70 V (hysteresis).
- **Battery heater:** switched on below 0 °C and off above 5 °C, but never when the battery is low (eclipse case).
- **External watchdog:** a hung firmware is reset within 1 s, independently of the MCU's own clock.
- **Derating:** every power part is used well below its rating.

## Board

![PCB top view](images/board_top.png)

## Schematic

![Schematic](images/schematic.png)

## Code structure

| Folder | Content |
|---|---|
| `firmware/src/` | Application, board support and drivers (C, no HAL) |
| `firmware/include/` | Pin map and driver headers |
| `firmware/Makefile`, `*.ld` | Build with `arm-none-eabi-gcc`, linker script for the STM32L431 |

## Firmware

A simple loop that runs once per second: read the sensors → apply the protection rules → print the telemetry and send it on CAN.

```bash
cd firmware
make            # needs arm-none-eabi-gcc
make flash      # ST-LINK on the SWD header J11
```

Debug console on J10 (115200 8N1):

```
status                  print all voltages, currents, temperature and bus states
on 3v3 | on 5v | on vbat    request a bus ON (also resets its trip counter)
off 3v3 | off 5v | off vbat
charge on | charge off  enable / disable the solar charger
```

Example output:

```
t=42s VBAT=3987mV IBAT=212mA Tbat=21.4C | SOLAR 6512mV 640mA | 3V3 3302mV 118mA ON | 5V 5049mV 0mA off | VBATbus off | heater off, charger charging
```

CAN frames (500 kbit/s, standard ID, little-endian): `0x100` = VBAT mV, IBAT mA, Tbat 0.1 °C, flags, trip count; `0x101` = solar, 3V3 bus and 5V bus currents in mA.

## Verification done

- Schematic ↔ design source: netlist compared pin by pin, **379 / 379 pins match**.
- PCB DRC (KiCad 7): **0 errors, 0 unconnected items**.
- Firmware: builds with `arm-none-eabi-gcc` with **0 warnings** (`-Wall -Wextra`), 15 kB flash.

## Status and next steps

Revision 1.0 design is complete and ready to order. **It has not been manufactured or tested yet.** Planned measurements after assembly:

- [ ] Order PCB, assemble, bring-up (power rails, firmware, sensors)
- [ ] Charger tests with a solar-panel emulator (MPP regulation, 1 A charge, 4.10 V float)
- [ ] Over-current trip and load-shedding tests with an electronic load
- [ ] Efficiency of the 3V3 and 5V converters vs load
- [ ] Thermal picture at full load
- [ ] Rev B: I2C slave command interface for the on-board computer, copper pours for the battery path

## Author

**Nour Abid**, Electronics & Embedded Systems Engineer · [LinkedIn](https://www.linkedin.com/in/abid-nour/) · [Portfolio](https://nourabid.netlify.app/)
