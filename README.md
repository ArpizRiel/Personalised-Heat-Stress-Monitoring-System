# Personalised Heat Stress Monitoring System
An IoT health monitoring project developed by **Group BitsyDB** for **ECC3313-1 (Embedded Systems Design)** at the Faculty of Engineering, Universiti Putra Malaysia (UPM). 

## About the Project
The **Personalised Heat Stress Monitoring System** is a wearable IoT prototype designed to keep workers and students safer during outdoor labor and non-air-conditioned workshop operations. It continuously tracks:
- **Environment:** Ambient temperature, humidity, and airborne gas levels
- **Physiology:** Heart rate and blood oxygen saturation (SpO₂)
- **Ergonomics:** Spine/posture tilt angle (with fall/prolonged-tilt alerting)

All readings are processed in real time on the device to determine whether the user is in **Normal**, **Warning**, or **Danger** state which can trigger alerts locally  (LED, vibration motor, and buzzer) and over the network (Telegram notification and webapp)

## Components Used

| Components  | Description |
| ------------- | ------------- |
| Arduino UNO R4 WiFi  | Main Microcontroller  |
| MAX30102 Sensor  | I2C Heart Rate Sensor  |
| BME280 Sensor  | I2C  Temperature Sensor  |
| MPU6050 Sensor  | I2C IMU Sensor |
| MQ-135 Sensor  | Analog Gas Sensor |
| PWM Vibration Motor  | Haptic feedback motor |
| Active Piezo Buzzer | Audible alarm module |
| ST7789 SPI TFT  | 1.54" TFT Display |
| 74HC4050 IC  | Converts 5V signal to 3.3V |
| 3.7 V Single-Cell 2000mAh LiPo Battery  | Energy for portable use  |
| 5V Solar Panel  | For harvesting solar energy and battery charging  |
| XL3163 USB-C | Solar + USB-C input LiPo Battery Charger |
| MT3608 Step-Up Converter  | Adjustable DC-DC step-up converter (3.3V -> 5V)  |



## Project Schematic (V1.5) 
<img width="1169" height="828" alt="Project_Schematic" src="https://github.com/user-attachments/assets/bd2fcfb9-441c-4c66-b8a3-05ca7394f328" />



## Project Members
1. Hairiel Haffiz bin Mat Rodzi (229200)
2. Ikmal Hadi bin Mohd Sani (230911)
3. Muhammad Najmi Izuddin bin Zakaria (229002)
4. Mohamed Ibrahim Abdulrahman Ahmed Eltigani (226911)
