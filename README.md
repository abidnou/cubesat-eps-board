# CubeSat 1U EPS: Electrical Power System board

*Personal project by Nour Abid · KiCad · 4-layer PCB · Power electronics · STM32 · CAN*

Power board for a 1U CubeSat. It charges a Li-ion battery from two solar panels (MPPT charger), produces the 3V3 and 5V rails, distributes three switchable power buses through the PC/104 stack connector, measures every voltage and current, and sends housekeeping telemetry over CAN. An STM32L431 runs the protection logic (over-current trips, load shedding, battery heater, external watchdog).

![3D view](images/board_3d.png)

## Board

![PCB](images/board_top.png)

## Schematic

![Schematic](images/schematic.png)

## Code

`firmware/` STM32L431 housekeeping firmware in C.
