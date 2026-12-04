# Parts for esp32u

Counts come from the board; the modules and the sensors are not in this list.

| Qty | Part | Also needed | References |
|---|---|---|---|
| 2 | Ceramic capacitor 100 nF, disc, 5 mm pitch |  | C2, C3 |
| 1 | DC barrel jack 5.5/2.1 mm, horizontal (optional, instead of the Power in terminal) |  | J_DC |
| 2 | Electrolytic capacitor 100 uF 10 V, radial 6.3 mm, 105 C, low ESR |  | C1, C4 |
| 2 | Female pin socket strip, 19 pins, 2.54 mm (the ESP module plugs in) |  | M1, M2 |
| 14 | Female pin socket, 1 pin, 2.54 mm (one per module pad) | Pin headers soldered on the module pads | MINI_IN+, MINI_IN-, MINI_OUT+, MINI_OUT-, MT_VIN+, MT_VIN-, MT_VOUT+, MT_VOUT-, TP_B+, TP_B-, TP_IN+, TP_IN-, TP_OUT+, TP_OUT- |
| 4 | M3 mounting hole (nothing to buy; M3 screws and spacers) |  | H1, H2, H3, H4 |
| 1 | Micro JST 1.25 mm 2-pin header, vertical (PicoBlade / MX1.25 type) | The matching plug with the battery pigtail | J_JST |
| 1 | Pin header 1x02, 2.54 mm, and a jumper |  | JP1 |
| 2 | Pluggable terminal header, 5.08 mm, horizontal, 2 positions (Phoenix MSTBA 2,5/2-G-5,08 or compatible) | The matching plug with screws, 2 positions (MSTB 2,5/2-ST-5,08 or compatible) | J_BAT, J_PWR |
| 4 | Pluggable terminal header, 5.08 mm, horizontal, 3 positions (Phoenix MSTBA 2,5/3-G-5,08 or compatible) | The matching plug with screws, 3 positions (MSTB 2,5/3-ST-5,08 or compatible) | J1, J2, J4, J_RLY |
| 2 | Pluggable terminal header, 5.08 mm, horizontal, 4 positions (Phoenix MSTBA 2,5/4-G-5,08 or compatible) | The matching plug with screws, 4 positions (MSTB 2,5/4-ST-5,08 or compatible) | J3, J_LED |
| 1 | Resettable fuse (PTC) 1 A PTC, 1812 |  | F1 |
| 2 | Resistor 100, 1/4 W, through-hole |  | R5, R6 |
| 2 | Resistor 100k, 1/4 W, through-hole |  | R1, R2 |
| 1 | Resistor 10k, 1/4 W, through-hole |  | R3 |
| 1 | Resistor 150, 1/4 W, through-hole |  | R4 |
| 5 | Resistor 330, 1/4 W, through-hole |  | R10, R11, R7, R8, R9 |
| 1 | SS14 Schottky, SMA (DO-214AC) package |  | D1 |
| 1 | TVS diode SA5.0A, 5 V standoff, DO-15 (stands on its end) |  | D2 |
| 4 | Test pad (nothing to buy) |  | TP_3V3, TP_5V, TP_GND, TP_VBAT |

Modules to buy: TP4056 (USB-C, with protection, OUT+/OUT- pads), MT3608 step-up, Mini560 step-down (3.3 V version), the ESP module.
