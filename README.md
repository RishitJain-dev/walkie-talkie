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

### Communication

The 2 ESP32 modules communicate together via ESPNOW

## PCB

The PCB was made in KiCAD. 

I used a 2 layer baord with all the components on the front side to minimise assembly costs. 

It uses 0603 and 0802 capacitors and resistors, as well as small SMD footprints, so JLC or PCBWAY assembly is strongly recommended. JLCPCB is generally cheaper.

## Schematic

I made this in KiCAD too, I used net labels and power labels instead of wires to make it easier to follow.

## Building

Buy 2 assembled PCBs, flash the firmware on both and start!

## Credits

ESPNOW for communication between 2 walkie talkies