# MPU6050 Custom IIO Driver for Raspberry Pi

A Linux kernel module that drives the MPU6050 6-axis IMU (accelerometer + gyroscope) through the Industrial I/O (IIO) subsystem, with interrupt-driven triggered buffer support. It is loaded via a Device Tree Overlay and has been verified on Raspberry Pi 5.

## Features
- Built on the Linux IIO framework
- Data-ready interrupt support via GPIO
- Accelerometer and gyroscope channels
- Triggered buffer with timestamps
- Adjustable sample rate (default: 10 Hz)
- Tested with Raspberry Pi kernel 6.8.0

## Hardware Requirements
- Raspberry Pi 5 (the only board verified so far; other models with I2C support may work but are untested)
- MPU6050 breakout module (e.g. GY-521)

### Wiring

| MPU6050 | Raspberry Pi    | Pin    |
|---------|-----------------|--------|
| VCC     | 3.3V            | Pin 1  |
| GND     | GND             | Pin 6  |
| SDA     | GPIO 2 (I2C1)   | Pin 3  |
| SCL     | GPIO 3 (I2C1)   | Pin 5  |
| INT     | GPIO 27         | Pin 13 |
