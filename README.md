# ESP32 Motor Speed Controller with MQTT

## Overview
This project implements a wireless motor speed controller with frequency measurement using an ESP32 microcontroller. It controls an MKS SERVOxxD close-loop stepper motor via RS485 communication, accepts speed commands through MQTT messages or serial input, and monitors actual motor speed through a belt-driven automotive speed sensor.

## System Configuration
The system uses a mechanical feedback loop to monitor actual motor speed:
- **Motor Output**: 50mm diameter pulley
- **Speed Sensor Input**: 25mm diameter pulley
- **Belt Drive**: Connects motor output to speed sensor
- **Pulley Ratio**: 2:1 (motor:sensor)
- **Speed Sensor**: Automotive type, 16 pulses per revolution
- **Pulse Measurement**: ESP32 pin A4 measures sensor output frequency

### Speed Calculation
- 1 motor revolution = 2 speed sensor revolutions = 32 pulses
- Motor RPM = (Frequency in Hz × 60) ÷ 32
- Frequency accuracy: 1Hz (using 1-second measurement windows)

## Features
- **WiFi Connectivity**: Connects to local WiFi network
- **MQTT Integration**: Subscribes to speed commands and publishes measured speeds
- **RS485 Communication**: Controls stepper motor using RS485 protocol
- **Frequency Measurement**: Real-time motor speed monitoring via speed sensor
- **Dual Input**: Accepts speed commands via MQTT or USB serial
- **Real-time Control**: Immediate motor response to speed changes
- **Status Feedback**: LED indicator, serial logging, frequency output pin, and MQTT speed reporting

## Hardware Requirements
- ESP32 development board (Adafruit Huzzah32 v2)
- MKS SERVOxxD close-loop stepper motor
- RS485 transceiver module
- Automotive speed sensor (16 pulses/revolution)
- Motor output pulley (50mm diameter)
- Speed sensor pulley (25mm diameter)  
- Belt for mechanical coupling
- WiFi network access
- MQTT broker

## Pin Configuration
```cpp
#define RX_PIN 33   // RS485 receive pin
#define TX_PIN 27   // RS485 transmit pin  
#define RE_PIN 15   // RS485 direction control pin
#define FREQ_INPUT_PIN A4   // Speed sensor input (GPIO36)
#define FREQ_OUTPUT_PIN A5  // Frequency detection output (GPIO4)
```

## Network Configuration
```cpp
const char* ssid = "fringeclass";           // WiFi SSID
const char* password = "reasonwillprevail"; // WiFi password
const char* mqttServer = "192.168.2.9";     // MQTT broker IP
const int mqttPort = 1883;                  // MQTT port
const char* mqttTopic = "speedo/target";    // Speed command topic (subscribe)
const char* mqttSpeedTopic = "speedo/speed"; // Measured speed topic (publish)
```

## Motor Speed Control
- **Speed Range**: 0-3000 (motor-specific units)
- **Default Speed**: 1000
- **Acceleration**: 250 (configurable)
- **Direction**: Forward (dir = 1)
- **Gear Ratio Compensation**: Speed divided by 2 in firmware

## Frequency Measurement
- **Input Pin**: A4 (GPIO36) - Speed sensor pulses
- **Output Pin**: A5 (GPIO4) - High when frequency > 0Hz
- **Measurement Method**: Interrupt-driven pulse counting
- **Accuracy**: 1Hz resolution (1-second measurement windows)
- **Display Rate**: 4Hz (250ms intervals)
- **Conversion Factor**: Currently set for MPH calculation (4.55 Hz/MPH)

## Communication Protocols

### MQTT Messages
- **Subscribe Topic**: `speedo/target`
- **Subscribe Payload**: Float value (0.0-200.0 MPH)
- **Subscribe Example**: Publishing "50.5" to topic sets target speed to 50.5 MPH

- **Publish Topic**: `speedo/speed`
- **Publish Payload**: Integer value (measured speed in whole MPH)
- **Publish Example**: System publishes "50" when measured speed is 49.75 MPH

### Serial Commands
- **Baud Rate**: 115200
- **Format**: Send MPH value followed by newline
- **Example**: Type "45.0" in serial monitor for 45 MPH target

### RS485 Motor Protocol
- **Baud Rate**: 9600, 8N1
- **Frame Format**: 7-byte command structure
- **Checksum**: Simple sum verification
- **Timeout**: 3000ms for acknowledgments

## Code Structure

### Main Functions
- `setup()`: Initialize hardware, WiFi, MQTT, and frequency measurement
- `loop()`: Handle MQTT messages, serial input, and frequency monitoring
- `callback()`: Process incoming MQTT messages
- `setupWiFi()`: Establish WiFi connection
- `reconnect()`: Maintain MQTT connection

### Motor Control Functions
- `speedModeRun()`: Send speed command to motor
- `getCheckSum()`: Calculate frame checksum
- `waitingForACK()`: Wait for motor response

### Frequency Measurement Functions
- `pulseCounter()`: Interrupt service routine for pulse counting
- `measureFrequency()`: Calculate and display frequency/speed

## Usage Instructions

1. **Power up the system**
   - ESP32 connects to WiFi automatically
   - Establishes MQTT connection
   - Motor initializes at speed 300

2. **Control via MQTT**
   - Publish MPH values (0.0-200.0) to topic `speedo/target`
   - System converts MPH to appropriate motor speed
   - Motor speed updates immediately

3. **Control via Serial**
   - Open serial monitor at 115200 baud
   - Type MPH value and press Enter
   - Valid range: 0.0-200.0 MPH

## Status Indicators
- **Built-in LED**: Toggles continuously when running
- **Pin A5**: High when frequency detected (> 0Hz), Low when no frequency
- **Serial Output**: Connection status, speed updates, and frequency measurements
- **MQTT Status**: Connection and subscription confirmations

## Frequency Display
The system continuously displays frequency, calculated speed, and motor commands:
```
Frequency: 227.5 Hz | Speed: 50 MPH | Motor Speed: 1034
```
- Updates every 250ms for real-time monitoring
- 1Hz accuracy for precise speed measurement
- Shows last motor speed command sent via RS485
- Speed displayed and published as whole MPH values

## Error Handling
- **Invalid Speed**: MPH values outside 0.0-200.0 range are rejected
- **WiFi Disconnection**: Automatic reconnection attempts
- **MQTT Disconnection**: Automatic reconnection with 5-second intervals
- **Motor Communication**: Timeout handling for RS485 responses

## Troubleshooting

### WiFi Issues
- Verify SSID and password in code
- Check WiFi signal strength
- Monitor serial output for connection status

### MQTT Issues
- Verify broker IP address and port
- Check MQTT credentials
- Ensure broker is accessible from ESP32

### Motor Issues
- Verify RS485 wiring connections
- Check motor power supply
- Ensure motor is in SR_vFOC mode
- Monitor serial output for communication errors

### Speed Sensor Issues
- Check belt tension and alignment
- Verify A4 pin connection to speed sensor
- Ensure proper power supply to speed sensor
- Monitor frequency readings in serial output
- Check for mechanical wear in pulleys/belt

## Technical Specifications
- **Microcontroller**: ESP32 (Adafruit Huzzah32 v2)
- **Communication**: WiFi 802.11 b/g/n, RS485
- **Protocol**: MQTT v3.1.1
- **Motor Interface**: RS485 (9600 baud)
- **Debug Interface**: USB Serial (115200 baud)
- **Frequency Measurement**: Interrupt-driven, 1Hz accuracy
- **Power Requirements**: 5V for motor, 3.3V for ESP32
- **Mechanical Ratio**: 2:1 motor-to-sensor pulley ratio
- **Sensor Resolution**: 16 pulses per revolution

## Future Enhancements
- Direction control via MQTT
- Acceleration parameter adjustment
- Position feedback integration
- Multiple motor support
- Web interface for configuration
- Auto-calibration routine for speed conversion factors
- Data logging and analytics
- Closed-loop speed control using sensor feedback
