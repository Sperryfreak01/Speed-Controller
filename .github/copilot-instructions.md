# GitHub Copilot Instructions for ESP32 Motor Speed Controller

## Project Overview
This is an ESP32-based motor speed controller with frequency measurement and MQTT integration. The system controls an MKS SERVOxxD close-loop stepper motor via RS485 communication and monitors actual motor speed through a belt-driven automotive speed sensor.

## System Architecture

### Hardware Components
- **ESP32**: Adafruit Huzzah32 v2 development board
- **Motor**: MKS SERVOxxD close-loop stepper motor
- **Communication**: RS485 transceiver for motor control
- **Speed Sensor**: Automotive speed sensor (16 pulses per revolution)
- **Mechanical Setup**:
  - Motor output pulley: 50mm diameter
  - Speed sensor pulley: 25mm diameter
  - Belt-driven 2:1 ratio (motor:sensor)
  - 1 motor revolution = 2 sensor revolutions = 32 pulses

### Pin Configuration
```cpp
#define RX_PIN 33               // RS485 receive
#define TX_PIN 27               // RS485 transmit
#define RE_PIN 15               // RS485 direction control
#define FREQ_INPUT_PIN A4       // Speed sensor input (GPIO36)
#define FREQ_OUTPUT_PIN A5      // Frequency detection output (GPIO4)
```

### Communication Protocols
- **WiFi**: Local network connectivity
- **MQTT**: 
  - Subscribe: `speedo/target` (receives MPH commands)
  - Publish: `speedo/speed` (sends measured MPH)
- **RS485**: Motor control at 9600 baud
- **Serial**: Debug output at 115200 baud

## Key Algorithms

### Frequency Measurement
- **Method**: Interrupt-driven pulse counting on pin A4
- **Window**: 1-second measurement intervals
- **Accuracy**: 1Hz resolution
- **Display**: Updates every 250ms

### Speed Conversion
```cpp
// System relationships:
// 1 motor revolution = 2 sensor revolutions = 32 pulses
// Motor RPM = (frequency_Hz × 60) ÷ 32 = frequency × 1.875
// MPH to frequency: targetMPH × HZ_TO_MPH_FACTOR (4.55)
// Frequency to motor units: frequency × 1.875
```

### MQTT Integration
- **Input**: Accepts MPH commands as float values (0.0-200.0)
- **Output**: Publishes measured speed when it changes
- **Auto-reconnection**: Handles WiFi and MQTT disconnections

## Code Structure

### Main Files
- `src/main.cpp`: Main application code
- `README.md`: Comprehensive documentation
- `platformio.ini`: PlatformIO configuration

### Key Functions
- `measureFrequency()`: Frequency measurement and MQTT publishing
- `callback()`: MQTT message processing
- `speedModeRun()`: RS485 motor control
- `pulseCounter()`: Interrupt service routine

### Global Variables
- `accurate1HzFrequency`: Current measured frequency
- `lastMotorSpeedSent`: Last commanded motor speed
- `previousSpeedMPH`: Previous speed for change detection

## Development Guidelines

### When suggesting code changes:
1. **Maintain interrupt safety**: Use `noInterrupts()`/`interrupts()` around shared variables
2. **Preserve timing**: Keep measurement intervals and display rates consistent
3. **Handle MQTT disconnections**: Always check `client.connected()`
4. **Validate ranges**: Motor speed 0-3000, MPH 0.0-200.0
5. **Use proper data types**: `uint16_t` for motor speeds, `float` for frequencies/MPH

### Code Style
- Use descriptive variable names
- Include units in comments (Hz, MPH, RPM)
- Maintain existing serial output formatting
- Preserve error handling and validation

### Testing Considerations
- Motor speed units may need calibration against actual measurements
- Frequency measurement accuracy depends on sensor signal quality
- MQTT timing should not interfere with real-time frequency measurement

## Common Tasks

### Adding new MQTT topics:
1. Define topic constant
2. Update callback or add publishing logic
3. Update documentation

### Modifying frequency measurement:
1. Consider interrupt timing impact
2. Update display formatting if needed
3. Verify conversion factors remain correct

### Motor control changes:
1. Respect RS485 protocol timing
2. Maintain speed range validation
3. Update conversion calculations if needed

## Dependencies
- WiFi library (ESP32)
- PubSubClient (MQTT)
- HardwareSerial (RS485)
- Standard Arduino libraries

This project emphasizes real-time performance, reliable communication, and accurate speed measurement for closed-loop motor control applications.
