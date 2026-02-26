# MPU6050 Custom IIO Driver for Raspberry Pi

Linux kernel module，使用 IIO subsystem 驅動 MPU6050（加速度計 + 陀螺儀 ），支援 interrupt-driven triggered buffer 讀取。  
專為 Raspberry Pi 5 設計，透過 Device Tree Overlay 載入。


## 功能特色
- 使用 Linux IIO framework
- 支持 data-ready interrupt（透過 GPIO）
- 提供 accel、gyro 
- Triggered buffer + timestamp
- Sample rate 可調（目前預設 10Hz）
- 相容 Raspberry Pi kernel 6.8.0

## 硬體需求
- Raspberry Pi（任何支援 I2C 的型號，如 4/5/Zero 2W）
- MPU6050 模組（GY-521 等）
- 接線：
  - VCC → 3.3V (Pin 1)
  - GND → GND (Pin 6)
  - SDA → GPIO 2 (Pin 3)
  - SCL → GPIO 3 (Pin 5)
  - INT → GPIO27 (Pin 13)  