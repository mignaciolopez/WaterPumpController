IP65-67 External box recommendations:

The rating comes from the box and from every hole in it, so the approach is to cut the holes once, fit connectors that are sealed themselves, and never open the box to add a sensor.

Box
- Use an IP65-67 enclosure in ABS or polycarbonate with a gasketed lid. Don't use metal, because it blocks WiFi. The antenna stays inside.
- Fit a breather vent (an M12 Gore-type membrane plug). It lets pressure and condensation out while keeping water out. This matters on the battery and solar node, which heats and cools every day.
- Put all connectors on the bottom face, so water runs away from the seals. Add a drip loop to every cable.

Connectors (the plug-and-play part)
- Use panel-mount M12 connectors, A-coded, 4 or 5 pin, with an O-ring and a locking thread. They're rated IP67 when mated and cheap. M8 does the same job if you need it smaller. The cheaper alternative is Weipu SP13 or GX16 connectors with an IP67 seal.
- A port is sealed only while something is plugged in, so every spare port needs a screw cap. The caps usually come with the connector.
- Keep pin 1 for 3V3, pin 2 for GND, and pins 3 and 4 for signal. The XKC-Y25 sensors are digital and one signal pin is enough. A distance sensor needs two (UART TX/RX, or trigger and echo). The DHT22 needs one.
- Make the standard port power-safe, with the signals tolerant of 3V3 only. Never put 5 V on the shared pins.
- Use a different connector size, or a different coding, for power. For example, M12 for sensors, and a 2-pin M8 or a waterproof barrel plug for the solar panel and the charger.

Fixed sensors
- Sensors that never move (the XKC probes on the tank wall) are easier with a PG7 or M12 cable gland and a long cable. A gland costs less than a connector, and it's sealed once.
- For sensors you will swap, buy ones with an M12 pigtail, or add a short M12 cable to the sensor.

Programming
- Use the OTA update that's already in the firmware. That way you never open the box or need a USB port.
- If you do want a USB port, use a waterproof USB-C panel connector with a cap, or the M12 connector wired to a UART header.

How the firmware knows which sensor is plugged in
- Today the pins are fixed per profile. Each connector is wired to a fixed GPIO, and the profile says what is on it. That is simple and reliable, and it needs no firmware change.
- For real auto-detect, put an ID resistor in the sensor plug (a divider read by an ADC pin, with one value per sensor type), or a 1-Wire ID chip (DS2431). Then a profile could enable a sensor on its port only when it sees the ID. That would need new firmware and a hardware change, so I'd only build it if you plan to swap sensors often.

Practically, I'd go with sealed M12 ports on fixed pins, plus caps, a breather vent and OTA. I'd add the ID-resistor detection only if you want to swap sensor types without reflashing.

If you tell me which sensors go on the box and how many ports you want, I can map them to the pins and write down the pinout for your profiles.
