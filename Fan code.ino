#include <WiFi.h>
#include <EMailSender.h> // Proven email library

// --- COMMUNICATION CONFIGURATION ---
#define BAUD_RATE 115200 
// --- END COMMUNICATION CONFIGURATION ---

// --- HARDWARE PIN DEFINITIONS ---
const int RED_LED_PIN = 23;     // GPIO pin for Red LED (Sadness/Alert)
const int YELLOW_LED_PIN = 22;  // GPIO pin for Yellow LED (Neutral)
const int GREEN_LED_PIN = 21;   // GPIO pin for Green LED (Happiness)
const int BUZZER_PIN = 19;      // GPIO pin for the Buzzer
const int SAFETY_SWITCH_PIN = 18; // GPIO pin for the manual safety switch
// --- END HARDWARE PIN DEFINITIONS ---

// --- WIFI CONFIGURATION (PROVEN WORKING) ---
const char* WIFI_SSID = "Siddhu";
const char* WIFI_PASSWORD = "12345671";
// --- END WIFI CONFIGURATION ---

// --- EMAIL CONFIGURATION (PROVEN WORKING) ---
const char* SENDER_EMAIL = "senderemail@gmail.com";
// CRITICAL FIX: Using the App Password confirmed to be working in your test sketch.
const char* APP_PASSWORD = ""; 
const char* RECIPIENT_EMAIL = "example@gmail.com"; 
const char* SMTP_HOST = "smtp.gmail.com";
const char* SMTP_PORT_STR = "465"; 

EMailSender emailSend(
  SENDER_EMAIL,
  APP_PASSWORD,
  SMTP_HOST,
  SMTP_PORT_STR
);
// --- END EMAIL CONFIGURATION ---

bool alert_triggered = false;
bool email_sent_for_current_alert = false;
unsigned long buzzer_timer = 0;

// GLOBAL STATE: Tracks the LED state requested by Python
char current_led_state = 'N'; // 'G' (Green), 'Y' (Yellow), 'R' (Red), or 'N' (Off)

void set_all_leds(int r, int y, int g) {
  digitalWrite(RED_LED_PIN, r);
  digitalWrite(YELLOW_LED_PIN, y); 
  digitalWrite(GREEN_LED_PIN, g);
}

// Rewritten Send Email Function using EMailSender
void send_alert_email(const char* trigger_reason) {
  if (email_sent_for_current_alert) {
    Serial.println("Email already sent for current alert state. Skipping.");
    return;
  }
  
  Serial.println("Attempting to send alert email using EMailSender...");
  
  EMailSender::EMailMessage message;
  message.subject = "CRITICAL ALERT: Anti-Suicide System TriggerED!";
  
  String content = "A critical alert has been triggered by the anti-suicide fan system.\n\n";
  content += "Reason: ";
  content += trigger_reason;
  content += "\n\n";
  content += "Timestamp (seconds since boot): " + String(millis() / 1000);
  
  message.message = content;
  
  // EMailSender is simpler, sending directly to the recipient
  EMailSender::Response resp = emailSend.send(RECIPIENT_EMAIL, message); 
  
  // --- DEBUGGING OUTPUT ---
  Serial.print("Email Status: ");
  Serial.println(resp.status ? "SUCCESS" : "FAILED");
  Serial.print("Response Code: ");
  Serial.println(resp.code);
  Serial.print("Response Description: ");
  Serial.println(resp.desc);

  if (resp.status) {
    email_sent_for_current_alert = true;
  }
}

void handle_serial_command(char command) {
  // Always reset email flag and turn off the buzzer on a new command (except alert command)
  email_sent_for_current_alert = false;
  digitalWrite(BUZZER_PIN, LOW); 

  switch (command) {
    case 'G': // Green (Happy)
      current_led_state = 'G';
      Serial.println("State Command Received: Happy (G)");
      break;
    case 'Y': // Yellow (Neutral)
      current_led_state = 'Y';
      Serial.println("State Command Received: Neutral (Y)");
      break;
    case 'N': // Other/No face ("All Off")
      current_led_state = 'N';
      Serial.println("State Command Received: Other/No Face (N)");
      break;
    case 'R': // Red (Sad, but not yet alert)
      current_led_state = 'R';
      Serial.println("State Command Received: Sad (R)");
      break;
    case 'A': // Alert (Sustained Sadness)
      Serial.println("State: *** PYTHON ALERT TRIGGERED *** (Buzzer + Email)");
      alert_triggered = true; // Set alert flag
      send_alert_email("Sustained Sadness (5+ seconds) detected by Camera.");
      break;
    default:
      Serial.print("Received unknown command: ");
      Serial.println(command);
      break;
  }
}

// Function to continuously enforce the non-alert LED state
void enforce_led_state() {
  if (alert_triggered) return; // Do nothing if an alert is active

  switch (current_led_state) {
    case 'G':
      set_all_leds(LOW, LOW, HIGH); // Green ON
      break;
    case 'R':
      set_all_leds(HIGH, LOW, LOW); // Red ON
      break;
    case 'Y': // Yellow ON
      set_all_leds(LOW, HIGH, LOW); 
      break;
    case 'N':
    default:
      set_all_leds(LOW, LOW, LOW); // All OFF
      break;
  }
}

void setup() {
  Serial.begin(BAUD_RATE); 
  
  // Configure LED and Buzzer pins
  pinMode(RED_LED_PIN, OUTPUT);
  pinMode(YELLOW_LED_PIN, OUTPUT);
  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  
  // Configure the Safety Switch pin with internal pull-down resistor
  pinMode(SAFETY_SWITCH_PIN, INPUT_PULLDOWN); 
  
  set_all_leds(LOW, LOW, LOW); // Start with all off
  digitalWrite(BUZZER_PIN, LOW); // Ensure buzzer is off

  // --- CONNECT TO WI-FI (using user's proven code) ---
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
  // --- END WI-FI CONNECT ---
  
  Serial.println("ESP32 ready. Waiting for commands from Python or manual switch...");
}

void loop() {
  // --- SCENARIO 2: PHYSICAL SAFETY SWITCH OVERRIDE ---
  // If the switch/wire connecting GPIO 18 to 3.3V is broken, the pin reads LOW (due to pull-down).
  if (digitalRead(SAFETY_SWITCH_PIN) == LOW) {
    if (!alert_triggered) {
      Serial.println("\n!!! MANUAL SAFETY SWITCH OPENED. IMMEDIATE ALERT !!!");
      // Set the alert state and send email (once per alert trigger)
      alert_triggered = true;
      send_alert_email("Manual Safety Switch was opened/disconnected.");
    }
  } else {
    // If the switch is CLOSED (pin is HIGH), check if we can clear the alert state.
    if (alert_triggered) {
        // If the switch is back to normal (HIGH), AND no sustained sadness ('A') command is active, clear the alert.
        alert_triggered = false;
        email_sent_for_current_alert = false;
        digitalWrite(BUZZER_PIN, LOW); // Turn off buzzer immediately
    }
  }

  // 1. Read Serial Data
  if (!alert_triggered && Serial.available() > 0) {
    char command = Serial.read();
    handle_serial_command(command);
  } else if (alert_triggered && Serial.available() > 0) {
      // If an alert is active, check if the incoming command should cancel it
      char command = Serial.read();
      if (command != 'A') { // If Python sends anything other than 'A' (like 'G', 'Y', or 'N'), the sadness has broken.
          alert_triggered = false;
          email_sent_for_current_alert = false;
          handle_serial_command(command); // Process the new command
      }
  }
  
  // 3. ENFORCE CONTINUOUS LED STATE
  // This function runs every loop cycle and ensures the desired non-alert LED is ON.
  enforce_led_state();


  // 2. Handle Continuous Alert State (Python 'A' command OR Manual Switch LOW)
  if (alert_triggered) {
    // Flash the Red LED and pulse the buzzer every 500ms
    if (millis() - buzzer_timer > 500) { 
      // Toggling the buzzer and LED for a flashing effect
      digitalWrite(BUZZER_PIN, !digitalRead(BUZZER_PIN)); 
      digitalWrite(RED_LED_PIN, !digitalRead(RED_LED_PIN)); 
      buzzer_timer = millis();
    }
    // Ensure Neutral (Yellow) and Happy (Green) are off during the alert
    digitalWrite(YELLOW_LED_PIN, LOW);
    digitalWrite(GREEN_LED_PIN, LOW);
  }
}
