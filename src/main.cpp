/**************** MKS SERVOxxD Close Loop Step Motor ***************
******************** arduino Example 11 ********************
**	Example Name：Motor speed mode operation
**  Example Purpose：Control the motor to run in speed mode through the serial port
**  Example Phenomena：After the program runs, it can be observed that
** 1. The LED light turns on/off once, the motor changes speed once, and the cycle runs continuously
** 2. If the operation fails, the LED light will flash quickly
**  Precautions：
** 1. The serial port and the USB download port share the serial port (0,1). When uploading the program via USB, unplug the serial cable first to avoid program upload failure
** 2. Set the motor working mode to SR_vFOC
** 3. If the program upload fails, you can try: press and hold the RESET button of UNO, and then click upload, and when the arduino displays "uploading", quickly release the button
**********************************************************/
//#include <SoftwareSerial.h>
#include <WiFi.h>
#include <PubSubClient.h>

// Wi-Fi and MQTT Configuration
const char* ssid = "fringeclass";           // Replace with your Wi-Fi SSID
const char* password = "reasonwillprevail";   // Replace with your Wi-Fi password
const char *mqtt_username = "kb2G6kXGEfyErkMpCWG7";
const char *mqtt_password = "kb2G6kXGEfyErkMpCWG7";
const char* mqttServer = "192.168.2.9"; //mattlovett.com";  // Replace with your MQTT broker address
const int mqttPort = 1883;                // MQTT port (default is 1883)
const char* mqttTopic = "speedo/target";    // MQTT topic to subscribe to
const char* mqttSpeedTopic = "speedo/speed";  // MQTT topic to publish measured speed

WiFiClient espClient;
PubSubClient client(espClient);

uint16_t motorSpeed = 1000; // Variable to store the motor speed


// Pin Definitions
#define RX_PIN 33  // D15(GPIO15) for receiving data
#define TX_PIN 27   // D32(GPIO32) for transmitting data
#define RE_PIN  15  // D8 for controlling the direction (receive or transmit)
#define FREQ_INPUT_PIN A4  // Pin A4 for frequency measurement (GPIO36 on Huzzah32 v2)
#define FREQ_OUTPUT_PIN A5  // Pin A5 for frequency output signal (GPIO4 on Huzzah32 v2)
uint8_t txBuffer[20];      //Sends data array
uint8_t rxBuffer[20];      //Receive data array
uint8_t rxCnt=0;          //Receive data count

uint16_t runSpeed=1000;    //motor running speed
uint8_t runDir  = 1;      //Motor running direction
const int en = 8; // Enable pin for RS485 transceiver (if needed, otherwise can be omitted)

// Frequency measurement variables
volatile unsigned long pulseCount1Hz = 0;
unsigned long lastFreq1HzMeasurement = 0;
float accurate1HzFrequency = 0.0;
const unsigned long FREQ_1HZ_INTERVAL = 1000; // 1000ms = 1Hz accuracy
const unsigned long FREQ_DISPLAY_INTERVAL = 250; // 250ms = 4 times per second display
unsigned long lastFreqDisplay = 0;

// Speed sensor conversion factor (Hz to MPH)
const float HZ_TO_MPH_FACTOR = 4.5511111111111202133333333333333;

// Track last motor speed command for display
uint16_t lastMotorSpeedSent = 0;

// Track previous measured speed for MQTT publishing
float previousSpeedMPH = -1.0; // Initialize to -1 to ensure first reading is published

uint8_t getCheckSum(uint8_t *buffer,uint8_t len);
void speedModeRun(uint8_t slaveAddr,uint8_t dir,uint16_t speed,uint8_t acc);
uint8_t waitingForACK(uint8_t len);
void IRAM_ATTR pulseCounter();
void measureFrequency();

//SoftwareSerial rs485Serial(RX_PIN, TX_PIN);
HardwareSerial motorSerial(2);

// Initialization of motorSerial moved to setup()

// Interrupt service routine for pulse counting
void IRAM_ATTR pulseCounter() {
  pulseCount1Hz++;
}

// Function to measure and display frequency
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
    float roundedSpeedMPH = round(speedMPH); // Round to whole units
    
    // Check if speed has changed and publish to MQTT
    if (roundedSpeedMPH != previousSpeedMPH) {
      // Publish measured speed to MQTT
      String speedString = String((int)roundedSpeedMPH); // Whole number
      client.publish(mqttSpeedTopic, speedString.c_str());
      
      Serial.print("Published speed to MQTT: ");
      Serial.print((int)roundedSpeedMPH);
      Serial.println(" MPH");

    Serial.print("Frequency: ");
    Serial.print(accurate1HzFrequency, 1);
    Serial.print(" Hz | Speed: ");
    Serial.print((int)roundedSpeedMPH);
    Serial.print(" MPH | Motor Speed: ");
    Serial.println(lastMotorSpeedSent);
      
      previousSpeedMPH = roundedSpeedMPH; // Update previous value
    }
    lastFreqDisplay = currentTime;
  }
}


// Function to handle incoming MQTT messages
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
  if (targetMPH >= 0.0 && targetMPH <= 200.0) { // Reasonable MPH range
    // Convert MPH to frequency (Hz)
    float targetFrequency = targetMPH * HZ_TO_MPH_FACTOR; //scale the speed to hz
    Serial.println("Target MPH: " + String(targetMPH, 1) + " | Target Frequency: " + String(targetFrequency, 1) + " Hz");
    
    
    // Convert frequency to motor speed units
    // System: 1 motor rev = 2 sensor revs = 32 pulses
    // Motor RPM needed = (target_frequency_Hz × 60) ÷ 32 = target_frequency × 1.875
    // Motor speed units likely represent RPM directly for this stepper controller
    float motorSpeedFloat = targetFrequency * 1.875; // target_frequency × 1.875 = required motor RPM
    motorSpeed = (uint16_t)motorSpeedFloat;
    
    // Clamp to valid motor speed range
    if (motorSpeed > 3000) motorSpeed = 3000;
    
    Serial.print("Target MPH: ");
    Serial.print(targetMPH, 1);
    Serial.print(" | Target Frequency: ");
    Serial.print(targetFrequency, 1);
    Serial.print(" Hz | Motor Speed: ");
    Serial.println(motorSpeed);
    
    lastMotorSpeedSent = motorSpeed; // Store for display
    speedModeRun(1, runDir, motorSpeed, 250); // Update motor speed on the motor
  } else {
    Serial.println("Invalid speed. Please enter a value between 0.0 and 200.0 MPH.");
  }
}

// Function to connect to Wi-Fi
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

// Function to reconnect to MQTT broker
void reconnect() {
  while (!client.connected()) {
    Serial.print("Attempting MQTT connection...");
    if (client.connect("ESP8266Client",mqtt_username, mqtt_password)) { // Replace with a unique client ID
      Serial.println("connected");
      client.subscribe(mqttTopic); // Subscribe to the topic
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" try again in 5 seconds");
      delay(5000);
    }
  }
}

void setup() {
  // Initialize the RS485 Serial communication
  // Set RE_PIN to LOW to receive data
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);
  digitalWrite(RE_PIN, LOW); // Put RS485 in receive mode
  motorSerial.begin(9600, SERIAL_8N1, RX_PIN, TX_PIN); // Baud rate for Servo42D_485
  //rs485Serial.begin(38400); 

  // Initialize frequency measurement
  pinMode(FREQ_INPUT_PIN, INPUT);
  pinMode(FREQ_OUTPUT_PIN, OUTPUT);
  digitalWrite(FREQ_OUTPUT_PIN, LOW); // Start with output low
  attachInterrupt(digitalPinToInterrupt(FREQ_INPUT_PIN), pulseCounter, RISING);
  lastFreqDisplay = millis();
  lastFreq1HzMeasurement = millis();

  Serial.begin(115200);
  while (!Serial) {
    ; // wait for serial port to connect. Needed for native USB port only
  }
  delay(3000);
  Serial.println("ESP8266 and Servo42D_485 communication initialized.");
  //lastMotorSpeedSent = 300; // Track initial motor speed
  //speedModeRun(1,runDir,300,250); //Slave address=1, acceleration=2
  
  // Initialize Wi-Fi and MQTT
  setupWiFi();
  client.setServer(mqttServer, mqttPort);
  client.setCallback(callback);
  client.connect("motorESP", mqtt_username, mqtt_password); // Connect to MQTT broker with username and password
  if (!client.connected()) {
    Serial.println("Failed to connect to MQTT broker");
    return;
  } else {
    Serial.println("Connected to MQTT broker");
  }
  client.subscribe(mqttTopic); // Subscribe to the topic for motor speed updates
  Serial.println("Subscribed to topic: " + String(mqttTopic));
  // Initialize the motorSerial communication
  Serial.println("Motor Serial communication initialized.");
  Serial.println("Waiting for MQTT messages to control motor speed...");


}



void loop() {

  if (!client.connected()) {
    Serial.print("Reconnecting");
    reconnect();
  }
  client.loop();

  // Measure frequency 4 times per second
  measureFrequency();

  uint8_t ackStatus;
  
  //speedModeRun(1,runDir,runSpeed,2); //Slave address=1, acceleration=2
  digitalWrite(LED_BUILTIN, digitalRead(LED_BUILTIN)^1);
    // Check if data is available on the Serial port
    
  if (Serial.available() > 0) {
    String input = Serial.readStringUntil('\n'); // Read input until newline
    float targetMPH = input.toFloat(); // Convert input to float for MPH

    // Validate the input speed (MPH range)
    if (targetMPH >= 0.0 && targetMPH <= 200.0) {
      // Convert MPH to frequency (Hz)
      float targetFrequency = targetMPH * HZ_TO_MPH_FACTOR;
      
      // Convert frequency to motor speed units
      float motorSpeedFloat = targetFrequency * 1.875; // target_frequency × 1.875 = required motor RPM
      runSpeed = (uint16_t)motorSpeedFloat;
      
      // Clamp to valid motor speed range
      if (runSpeed > 3000) runSpeed = 3000;
      
      Serial.print("Target MPH: ");
      Serial.print(targetMPH, 1);
      Serial.print(" | Target Frequency: ");
      Serial.print(targetFrequency, 1);
      Serial.print(" Hz | Motor Speed: ");
      Serial.println(runSpeed);
      
      lastMotorSpeedSent = runSpeed; // Store for display
      speedModeRun(1,runDir,runSpeed,250); //Slave address=1, acceleration=2
    } else {
      Serial.println("Invalid speed. Please enter a value between 0.0 and 200.0 MPH.");
    }
  }


  //ackStatus = waitingForACK(5);      //Wait for the motor to answer
  
  
  //delay(2000);    //Delay 3000 milliseconds
}

/*http://ha.mattlovett.com/
Function: Serial port sends speed mode operation command
Input: slaveAddr slave address
       dir running direction
       speed running speed
       acc acceleration
*/
void speedModeRun(uint8_t slaveAddr,uint8_t dir,uint16_t speed,uint8_t acc)
{
  int i;
  uint16_t checkSum = 0;

  txBuffer[0] = 0xFA;       //frame header
  txBuffer[1] = slaveAddr;  //slave address
  txBuffer[2] = 0xF6;       //function code
  txBuffer[3] = (dir<<7) | ((speed>>8)&0x0F); //High 4 bits for direction and speed
  txBuffer[4] = speed&0x00FF;   //8 bits lower
  txBuffer[5] = acc;            //acceleration
  txBuffer[6] = getCheckSum(txBuffer,6);  //Calculate checksum
  

  //rs485Serial.write(txBuffer,7);
  motorSerial.write(txBuffer,7);

}

/*
Function: Calculate the checksum of a set of data
Input: buffer data to be verified
        size The number of data to be verified
output: checksum  
*/
uint8_t getCheckSum(uint8_t *buffer,uint8_t size)
{
  uint8_t i;
  uint16_t sum=0;
  for(i=0;i<size;i++)
    {
      sum += buffer[i];  //Calculate accumulated value
    }
  return(sum&0xFF);     //return checksum
}

/*
Function: Wait for the response from the lower computer, set the timeout time to 3000ms
Input: len Length of the response frame
output:
   Run successfully 1
   failed to run 0
   timeout no reply 0
*/
uint8_t waitingForACK(uint8_t len)
{
  uint8_t retVal;       //return value
  unsigned long sTime;  //timing start time
  unsigned long time;  //current moment
  uint8_t rxByte;      

  sTime = millis();    //get the current moment
  rxCnt = 0;           //Receive count value set to 0
  while(1)
  {
    if (motorSerial.available() > 0)     //The serial port receives data
    {
      rxByte = motorSerial.read();       //read 1 byte data
      if(rxCnt != 0)
      {
        rxBuffer[rxCnt++] = rxByte; //Storing data
      }
      else if(rxByte == 0xFB)       //Determine whether the frame header
      {
        rxBuffer[rxCnt++] = rxByte;   //store frame header
      }
    }

    if(rxCnt == len)    //Receive complete
    {
      if(rxBuffer[len-1] == getCheckSum(rxBuffer,len-1))
      {
        retVal = rxBuffer[3];   //checksum correct
        break;                  //exit while(1)
      }
      else
      {
        rxCnt = 0;  //Verification error, re-receive the response
      }
    }

    time = millis();
    if((time - sTime) > 3000)   //Judging whether to time out
    {
      retVal = 0;
      break;                    //timeout, exit while(1)
    }
  }
  return(retVal);
}
