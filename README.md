# CRSF to PPM Converter

A small embedded hardware project that converts RC control signals from the **CRSF (Crossfire) protocol** into **PPM (Pulse Position Modulation)** output.

The project was created as a practical experiment with RC communication protocols and embedded signal processing.

## Project Overview

The device receives channel data over a CRSF serial connection, processes the incoming channel values, and generates a corresponding PPM signal.

This allows equipment that supports PPM input to work with a CRSF-based RC system.

## Main Features

- CRSF serial signal input
- RC channel data decoding
- CRSF-to-PPM signal conversion
- PPM signal generation
- Embedded firmware implementation

## Hardware

- Microcontroller: CH552t
- CRSF input: UART
- PPM output: GPIO

## Implementation

The project focuses on protocol handling, signal timing, and reliable generation of PPM output from decoded RC channel data.

## Project Status

Experimental / Tested on hardware

---

**Author:** Denys Chornoshchokov
