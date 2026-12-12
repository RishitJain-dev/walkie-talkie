# walkie talkie

a custom pcb walkie talkie with a microphone, headphone connector, and a esp32 micro-controller

## Features

- AIO PCB:
    - ESP32 WROOM 1U
    - Microphone
    - LiPo battery connetcor and charging module
    - MAX amplifier
    - 8 ohm speaker connector
    - USB C connector to charge/flash the mcu
    - Reset and flash buttons

<img width="791" height="727" alt="Screenshot 2026-12-12 153833" src="https://github.com/user-attachments/assets/d6f168fa-28f5-4c6e-b6a5-10f8806911ad" />


### Communication

The 2 ESP32 modules communicate together via ESPNOW

## PCB

The PCB was made in KiCAD. 

I used a 2 layer baord with all the components on the front side to minimise assembly costs. 

It uses 0603 and 0802 capacitors and resistors, as well as small SMD footprints, so JLC or PCBWAY assembly is strongly recommended. JLCPCB is generally cheaper.

<img width="565" height="699" alt="Screenshot 2026-12-12 154658" src="https://github.com/user-attachments/assets/de94cc4a-d4c0-44be-9f08-6bdb9a249e35" />


## Schematic

I made this in KiCAD too, I used net labels and power labels instead of wires to make it easier to follow.

<img width="1392" height="692" alt="Screenshot 2026-12-12 154710" src="https://github.com/user-attachments/assets/1a25bfab-bf55-4f6c-bb01-e1d0a62c578c" />


## Building

Buy 2 assembled PCBs, flash the firmware on both and start!

## Credits

ESPNOW for communication between 2 walkie talkies
