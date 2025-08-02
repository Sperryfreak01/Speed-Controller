/**************** MKS SERVOxxD Close Loop Step Motor ***************
******************** arduino Example 11 ********************
**  Example Name: Motor speed mode operation
**  Example Purpose: Control the motor to run in speed mode through the serial port
**  Example Phenomena: After the program runs, it can be observed that
**    1. The LED light turns on/off once, the motor changes speed once, and the cycle runs continuously
**    2. If the operation fails, the LED light will flash quickly
**  Precautions:
**    1. The serial port and the USB download port share the serial port (0,1). When uploading the program via USB, unplug the serial cable first to avoid program upload failure
**    2. Set the motor working mode to SR_vFOC
**    3. If the program upload fails, you can try: press and hold the RESET button of UNO, and then click upload, and when the arduino displays "uploading", quickly release the button
**********************************************************/

#include <WiFi.h>
#include <PubSubClient.h>

// ====================================================================================
// CONFIGURATION
// ====================================================================================

// Wi-Fi and MQTT Configuration
const char* ssid = "fringeclass";                      // WiFi SSID
const char* password = "reasonwillprevail";             // WiFi password
const char* mqtt_username = "kb2G6kXGEfyErkMpCWG7";     // MQTT username
const char* mqtt_password = "kb2G6kXGEfyErkMpCWG7";     // MQTT password
const char* mqttServer = "192.168.2.9";                // MQTT broker address
const int mqttPort = 1883;                             // MQTT port (default: 1883)
const char* mqttTopic = "speedo/target";               // MQTT topic to subscribe to
const char* mqttSpeedTopic = "speedo/speed";           // MQTT topic to publish measured speed

// Pin Definitions
#define RX_PIN 33               // RS485 receive pin (GPIO33)
#define TX_PIN 27               // RS485 transmit pin (GPIO27)
#define RE_PIN 15               // RS485 direction control pin (GPIO15)
#define FREQ_INPUT_PIN A4       // Speed sensor input pin (GPIO36 on Huzzah32 v2)
#define FREQ_OUTPUT_PIN A5      // Frequency detection output pin (GPIO4 on Huzzah32 v2)

// Motor Control Constants
const uint16_t MAX_MOTOR_SPEED = 3000;                // Maximum motor speed units
const float MAX_MPH = 200.0;                          // Maximum speed in MPH

// Frequency Measurement Constants
const unsigned long FREQ_1HZ_INTERVAL = 1000;         // 1000ms = 1Hz accuracy
const unsigned long FREQ_DISPLAY_INTERVAL = 250;      // 250ms = 4Hz display rate

// Speed Conversion Constants
const float HZ_TO_MPH_FACTOR = 4.5511111111111202133333333333333;  // Hz to MPH conversion factor
const float FREQ_TO_MOTOR_FACTOR = 1.875;             // Frequency to motor speed conversion

// ====================================================================================
// GLOBAL VARIABLES
// ====================================================================================

// MQTT and WiFi clients
WiFiClient espClient;
PubSubClient client(espClient);

// Motor control variables
uint16_t motorSpeed = 1000;                           // Current motor speed
uint16_t runSpeed = 1000;                             // Motor running speed
uint8_t runDir = 1;                                   // Motor direction (1 = forward)
uint16_t lastMotorSpeedSent = 0;                      // Track last motor speed command

// Communication buffers
uint8_t txBuffer[20];                                 // RS485 transmit buffer
uint8_t rxBuffer[20];                                 // RS485 receive buffer
uint8_t rxCnt = 0;                                    // Receive data count

// Frequency measurement variables
volatile unsigned long pulseCount1Hz = 0;             // Pulse counter (interrupt-driven)
unsigned long lastFreq1HzMeasurement = 0;            // Last frequency measurement timestamp
unsigned long lastFreqDisplay = 0;                   // Last display update timestamp
float accurate1HzFrequency = 0.0;                    // Measured frequency in Hz
float previousSpeedMPH = -1.0;                       // Previous speed for change detection

// Hardware serial for motor communication
HardwareSerial motorSerial(2);

// ====================================================================================
// FUNCTION DECLARATIONS
// ====================================================================================

uint8_t getCheckSum(uint8_t *buffer, uint8_t len);
void speedModeRun(uint8_t slaveAddr, uint8_t dir, uint16_t speed, uint8_t acc);
uint8_t waitingForACK(uint8_t len);
void IRAM_ATTR pulseCounter();
void measureFrequency();
void callback(char* topic, byte* payload, unsigned int length);
void setupWiFi();
void reconnect();

// ====================================================================================
// INTERRUPT SERVICE ROUTINES
// ====================================================================================

/**
 * @brief Interrupt service routine for pulse counting
 * @note Called on every rising edge of the speed sensor signal
 */
void IRAM_ATTR pulseCounter() {
    pulseCount1Hz++;
}

// ====================================================================================
// FREQUENCY MEASUREMENT AND DISPLAY
// ====================================================================================

/**
 * @brief Measures frequency and handles MQTT publishing of speed changes
 * @note Called every loop iteration, updates display every 250ms
 */
void measureFrequency() {
    unsigned long currentTime = millis();
    
    // Measure accurate frequency over 1 second
    if (currentTime - lastFreq1HzMeasurement >= FREQ_1HZ_INTERVAL) {
        // Disable interrupts while reading pulse count
        noInterrupts();
        unsigned long pulses1Hz = pulseCount1Hz;
        pulseCount1Hz = 0;
        interrupts();
        
        // Calculate accurate frequency: pulses per 1000ms = Hz
        accurate1HzFrequency = (float)pulses1Hz;
        
        // Control output pin based on frequency
        if (accurate1HzFrequency > 0.0) {
            digitalWrite(FREQ_OUTPUT_PIN, HIGH);
        } else {
            digitalWrite(FREQ_OUTPUT_PIN, LOW);
        }
        
        lastFreq1HzMeasurement = currentTime;
    }
    
    // Display frequency at 4Hz (every 250ms)
    if (currentTime - lastFreqDisplay >= FREQ_DISPLAY_INTERVAL) {
        float speedMPH = accurate1HzFrequency / HZ_TO_MPH_FACTOR;
        float roundedSpeedMPH = round(speedMPH);
        
        // Check if speed has changed and publish to MQTT
        if (roundedSpeedMPH != previousSpeedMPH) {
            // Publish measured speed to MQTT
            String speedString = String((int)roundedSpeedMPH);
            client.publish(mqttSpeedTopic, speedString.c_str());
            
            Serial.print("Published speed to MQTT: ");
            Serial.print((int)roundedSpeedMPH);
            Serial.println(" MPH");
            
            previousSpeedMPH = roundedSpeedMPH;
        }
        
        // Display current status
        Serial.print("Frequency: ");
        Serial.print(accurate1HzFrequency, 1);
        Serial.print(" Hz | Speed: ");
        Serial.print((int)roundedSpeedMPH);
        Serial.print(" MPH | Motor Speed: ");
        Serial.println(lastMotorSpeedSent);
        
        lastFreqDisplay = currentTime;
    }
}

// ====================================================================================
// MQTT MESSAGE HANDLING
// ====================================================================================

/**
 * @brief Handles incoming MQTT messages for speed control
 * @param topic MQTT topic
 * @param payload Message payload
 * @param length Payload length
 */
void callback(char* topic, byte* payload, unsigned int length) {
    String message;
    for (int i = 0; i < length; i++) {
        message += (char)payload[i];
    }

    Serial.print("Message received on topic ");
    Serial.print(topic);
    Serial.print(": ");
    Serial.println(message);

    // Convert the message to a float for MPH input
    float targetMPH = message.toFloat();
    if (targetMPH >= 0.0 && targetMPH <= MAX_MPH) {
        // Convert MPH to frequency (Hz)
        float targetFrequency = targetMPH * HZ_TO_MPH_FACTOR;
        Serial.println("Target MPH: " + String(targetMPH, 1) + 
                      " | Target Frequency: " + String(targetFrequency, 1) + " Hz");
        
        // Convert frequency to motor speed units
        // System: 1 motor rev = 2 sensor revs = 32 pulses
        // Motor RPM needed = (target_frequency_Hz × 60) ÷ 32 = target_frequency × 1.875
        float motorSpeedFloat = targetFrequency * FREQ_TO_MOTOR_FACTOR;
        motorSpeed = (uint16_t)motorSpeedFloat;
        
        // Clamp to valid motor speed range
        if (motorSpeed > MAX_MOTOR_SPEED) {
            motorSpeed = MAX_MOTOR_SPEED;
        }
        
        Serial.print("Target MPH: ");
        Serial.print(targetMPH, 1);
        Serial.print(" | Target Frequency: ");
        Serial.print(targetFrequency, 1);
        Serial.print(" Hz | Motor Speed: ");
        Serial.println(motorSpeed);
        
        lastMotorSpeedSent = motorSpeed;
        speedModeRun(1, runDir, motorSpeed, 250);
    } else {
        Serial.println("Invalid speed. Please enter a value between 0.0 and " + 
                      String(MAX_MPH, 1) + " MPH.");
    }
}

// ====================================================================================
// NETWORK FUNCTIONS
// ====================================================================================

/**
 * @brief Establishes WiFi connection
 */
void setupWiFi() {
    delay(10);
    Serial.println();
    Serial.print("Connecting to ");
    Serial.println(ssid);

    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    Serial.println("");
    Serial.println("WiFi connected");
    Serial.println("IP address: ");
    Serial.println(WiFi.localIP());
}

/**
 * @brief Reconnects to MQTT broker
 */
void reconnect() {
    while (!client.connected()) {
        Serial.print("Attempting MQTT connection...");
        if (client.connect("ESP8266Client", mqtt_username, mqtt_password)) {
            Serial.println("connected");
            client.subscribe(mqttTopic);
        } else {
            Serial.print("failed, rc=");
            Serial.print(client.state());
            Serial.println(" try again in 5 seconds");
            delay(5000);
        }
    }
}

// ====================================================================================
// SETUP FUNCTION
// ====================================================================================

void setup() {
    // Initialize serial communication
    Serial.begin(115200);
    while (!Serial) {
        ; // Wait for serial port to connect
    }
    delay(3000);
    
    // Initialize LED
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);
    
    // Initialize RS485 communication
    pinMode(RE_PIN, OUTPUT);
    digitalWrite(RE_PIN, LOW); // Put RS485 in receive mode
    motorSerial.begin(9600, SERIAL_8N1, RX_PIN, TX_PIN);
    
    // Initialize frequency measurement
    pinMode(FREQ_INPUT_PIN, INPUT);
    pinMode(FREQ_OUTPUT_PIN, OUTPUT);
    digitalWrite(FREQ_OUTPUT_PIN, LOW);
    attachInterrupt(digitalPinToInterrupt(FREQ_INPUT_PIN), pulseCounter, RISING);
    
    // Initialize timing variables
    lastFreqDisplay = millis();
    lastFreq1HzMeasurement = millis();
    
    Serial.println("ESP32 Motor Speed Controller initialized.");
    
    // Initialize Wi-Fi and MQTT
    setupWiFi();
    client.setServer(mqttServer, mqttPort);
    client.setCallback(callback);
    
    // Connect to MQTT broker
    if (client.connect("motorESP", mqtt_username, mqtt_password)) {
        Serial.println("Connected to MQTT broker");
        client.subscribe(mqttTopic);
        Serial.println("Subscribed to topic: " + String(mqttTopic));
    } else {
        Serial.println("Failed to connect to MQTT broker");
        return;
    }
    
    Serial.println("Motor Serial communication initialized.");
    Serial.println("Waiting for MQTT messages to control motor speed...");
}


// ====================================================================================
// MAIN LOOP
// ====================================================================================

void loop() {
    // Maintain MQTT connection
    if (!client.connected()) {
        Serial.print("Reconnecting to MQTT...");
        reconnect();
    }
    client.loop();

    // Measure frequency and update display
    measureFrequency();

    // Toggle built-in LED to indicate system is running
    digitalWrite(LED_BUILTIN, digitalRead(LED_BUILTIN) ^ 1);
    
    // Handle serial input for manual speed control
    if (Serial.available() > 0) {
        String input = Serial.readStringUntil('\n');
        float targetMPH = input.toFloat();

        if (targetMPH >= 0.0 && targetMPH <= MAX_MPH) {
            // Convert MPH to frequency (Hz)
            float targetFrequency = targetMPH * HZ_TO_MPH_FACTOR;
            
            // Convert frequency to motor speed units
            float motorSpeedFloat = targetFrequency * FREQ_TO_MOTOR_FACTOR;
            runSpeed = (uint16_t)motorSpeedFloat;
            
            // Clamp to valid motor speed range
            if (runSpeed > MAX_MOTOR_SPEED) {
                runSpeed = MAX_MOTOR_SPEED;
            }
            
            Serial.print("Target MPH: ");
            Serial.print(targetMPH, 1);
            Serial.print(" | Target Frequency: ");
            Serial.print(targetFrequency, 1);
            Serial.print(" Hz | Motor Speed: ");
            Serial.println(runSpeed);
            
            lastMotorSpeedSent = runSpeed;
            speedModeRun(1, runDir, runSpeed, 250);
        } else {
            Serial.println("Invalid speed. Please enter a value between 0.0 and " + 
                          String(MAX_MPH, 1) + " MPH.");
        }
    }
}

// ====================================================================================
// MOTOR CONTROL FUNCTIONS
// ====================================================================================

/**
 * @brief Sends speed command to motor via RS485
 * @param slaveAddr Slave address (typically 1)
 * @param dir Direction (1 = forward, 0 = reverse)
 * @param speed Motor speed in controller units
 * @param acc Acceleration value
 */
void speedModeRun(uint8_t slaveAddr, uint8_t dir, uint16_t speed, uint8_t acc) {
    txBuffer[0] = 0xFA;                                    // Frame header
    txBuffer[1] = slaveAddr;                               // Slave address
    txBuffer[2] = 0xF6;                                    // Function code
    txBuffer[3] = (dir << 7) | ((speed >> 8) & 0x0F);     // Direction and speed high bits
    txBuffer[4] = speed & 0x00FF;                          // Speed low bits
    txBuffer[5] = acc;                                     // Acceleration
    txBuffer[6] = getCheckSum(txBuffer, 6);                // Checksum

    motorSerial.write(txBuffer, 7);
}

/**
 * @brief Calculates checksum for RS485 communication
 * @param buffer Data buffer
 * @param size Number of bytes to include in checksum
 * @return Calculated checksum
 */
uint8_t getCheckSum(uint8_t *buffer, uint8_t size) {
    uint16_t sum = 0;
    for (uint8_t i = 0; i < size; i++) {
        sum += buffer[i];
    }
    return (sum & 0xFF);
}

/**
 * @brief Waits for acknowledgment from motor controller
 * @param len Expected response frame length
 * @return 1 if successful, 0 if failed or timeout
 * @note Currently unused but available for future implementation
 */
uint8_t waitingForACK(uint8_t len) {
    uint8_t retVal;
    unsigned long sTime = millis();
    
    rxCnt = 0;
    
    while (1) {
        if (motorSerial.available() > 0) {
            uint8_t rxByte = motorSerial.read();
            
            if (rxCnt != 0) {
                rxBuffer[rxCnt++] = rxByte;
            } else if (rxByte == 0xFB) {        // Frame header for response
                rxBuffer[rxCnt++] = rxByte;
            }
        }

        if (rxCnt == len) {                     // Received complete frame
            if (rxBuffer[len - 1] == getCheckSum(rxBuffer, len - 1)) {
                retVal = rxBuffer[3];           // Checksum correct
                break;
            } else {
                rxCnt = 0;                      // Checksum error, retry
            }
        }

        // Check for timeout (3 seconds)
        if ((millis() - sTime) > 3000) {
            retVal = 0;                         // Timeout
            break;
        }
    }
    
    return retVal;
}
