import cv2
import time
import serial
# RESTORED: This import is correct for the stable fer version (e.g., 2021.0.0)
from fer import FER 

# --- CONFIGURATION ---
 # must check this COM port accoring to ur device manager 
SERIAL_PORT = 'COM13'  # <<< CHANGE THIS TO YOUR ESP32's SERIAL PORT (e.g., '/dev/ttyUSB0' or 'COM4')
BAUD_RATE = 115200
SAD_THRESHOLD_SECONDS = 5.0 # <<< CUSTOMIZE: Change this value to adjust the required duration of continuous sadness (in seconds).
# --- END CONFIGURATION ---

# State Variables++++++++++
is_sad_start_time = None
last_command_sent = None

try:
    # Initialize Serial Connection
    ser = serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=0.1, write_timeout=0.1) # Added timeouts for robustness
    print(f"Serial connection established on {SERIAL_PORT} at {BAUD_RATE} bps.")
    time.sleep(2) # Give time for the connection to initialize
except serial.SerialException as e:
    print(f"Error opening serial port {SERIAL_PORT}: {e}")
    print("Please check the port name and if the ESP32 is connected.")
    exit()

# Initialize webcam
cap = cv2.VideoCapture(0)

# Initialize the FER detector
# This uses the default classifier path for the stable version
detector = FER(mtcnn=True) 

# Helper function to send command only if it's different from the last one
def send_command(command_char):
    global last_command_sent
    if command_char != last_command_sent:
        try:
            # Clear input/output buffers before sending new, critical command
            ser.flushInput()
            ser.flushOutput() 
            
            ser.write(command_char.encode('utf-8'))
            print(f"Sent command: {command_char}")
            last_command_sent = command_char
        except serial.SerialTimeoutException:
            print("Serial write timeout.")
        except Exception as e:
            print(f"Error sending data: {e}")

print("Starting Emotion Detection loop. Press 'q' to quit...")
while True:
    ret, frame = cap.read()
    if not ret:
        break

    # Detect emotions in the frame
    result = detector.detect_emotions(frame)
    dominant_emotion = None
    
    # Process only the first detected face (or handle no face)
    if result:
        face = result[0] # Focus on the first face
        (x, y, w, h) = face["box"]
        
        # Find the most likely emotion and its score
        emotion, score = max(face["emotions"].items(), key=lambda item: item[1])
        
        # --- COMMAND MAPPING & VISUALS ---
        color = (0, 255, 0) # Default Green
        
        if emotion == 'sad':
            color = (0, 0, 255) # Red for Sad
            dominant_emotion = 'R' # Command for Red LED
        elif emotion == 'happy':
            color = (255, 0, 0) # Blue/Green for Happy
            dominant_emotion = 'G' # Command for Green LED
        elif emotion == 'neutral': # <<< UPDATED: Neutral sends 'Y'
            color = (0, 255, 255) # Yellow (Visual feedback)
            dominant_emotion = 'Y' # Command for Yellow LED
        else:
            # Other emotions ('anger', 'fear', etc.) map to 'N' ("All Off")
            color = (128, 128, 128) # Grey for Other
            dominant_emotion = 'N' # Command for All OFF

        cv2.rectangle(frame, (x, y), (x + w, y + h), color, 2)
        cv2.putText(frame, f"{emotion} ({score:.2f})", (x, y - 10),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.9, (255, 255, 255), 2)


        # --- SCENARIO 1: SADNESS DURATION LOGIC ---
        current_time = time.time()
        
        if dominant_emotion == 'R':
            if is_sad_start_time is None:
                # Sadness just started, record the time
                is_sad_start_time = current_time
                print("Sadness detected. Starting timer...")
                
            # Check if sadness duration exceeds the threshold
            time_difference = current_time - is_sad_start_time
            if time_difference >= SAD_THRESHOLD_SECONDS:
                # ALERT TRIGGERED
                send_command('A') # 'A' for Alert (Buzzer + Email)
                
                # Reset the timer so it doesn't immediately re-trigger the alert
                is_sad_start_time = None 
                print("\nALERT! Sadness sustained for over 5 seconds. Alert sent.\n")
            else:
                # Still sad, but not yet over the threshold. Send Red command.
                send_command('R')
                cv2.putText(frame, f"Sustained Sad: {SAD_THRESHOLD_SECONDS - time_difference:.1f}s left", (x, y + h + 25),
                            cv2.FONT_HERSHEY_SIMPLEX, 0.7, (0, 0, 255), 2)
                
        else:
            # If the emotion is NOT sad (Happy or Neutral/Other), reset the sadness timer
            if is_sad_start_time is not None:
                print("Sadness broken. Timer reset.")
            is_sad_start_time = None
            
            # Send the appropriate LED command (G, Y, or N)
            send_command(dominant_emotion)

    else:
        # No face detected
        if is_sad_start_time is not None:
            print("No face detected. Resetting sadness timer.")
        is_sad_start_time = None
        
        # Send 'N' command for "no face" (All LEDs off)
        send_command('N')

    cv2.imshow("Emotion Detector", frame)

    # Press 'q' to quit
    if cv2.waitKey(1) & 0xFF == ord('q'):
        break

# --- CLEANUP ---
print("Closing application...")
ser.close()
cap.release()
cv2.destroyAllWindows()
