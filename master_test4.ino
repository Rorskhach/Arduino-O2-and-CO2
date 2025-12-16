#include <WiFi.h>
#include <WiFiServer.h>
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <esp_log.h>
#define SCREEN_WIDTH 128 // OLED display width, in pixels
#define SCREEN_HEIGHT 64 // OLED display height, in pixels
#define OLED_RESET    -1 // Reset pin # (or -1 if sharing Arduino reset pin)
#define SCREEN_ADDRESS 0x3C
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

const char* ssid = "Respirometer_IoT";
const char* password = "36294756";
const int port = 11000; // Port on which the master will listen
const char* o2disp = "";
const char* co2disp = "";
unsigned long lastFileReopen = 0;
const unsigned long fileReopenInterval = 300000; // Reopen file every 5 minutes


WiFiServer server(port);
bool connectedToWiFi = false;
bool sdcardstatus = false;
const int chipSelect = 5; // Chip select pin for the SD card module
String filename;
String dataBuffer = "";
const int bufferSize = 128; // Adjust the buffer size as needed
unsigned long startTime;


void writeBufferToFile() {
    File file = SD.open(filename, FILE_APPEND);
    if (file) {
        file.print(dataBuffer);
        file.close();
        dataBuffer = ""; // Clear the buffer after writing
        Serial.println("Buffered data written to SD card.");
        display.println("Data written to SD card");
    } else {
        Serial.println("Error writing buffered data to SD card.");
        display.println("Error writing to SD card");
    }
}

void reopenFileIfNeeded() {
    unsigned long currentTime = millis();
    if (currentTime - lastFileReopen >= fileReopenInterval) {
        lastFileReopen = currentTime;

        // Close and reopen the file
        File file = SD.open(filename, FILE_APPEND);
        if (file) {
            file.close();
            Serial.println("File closed and reopened successfully.");
        } else {
            Serial.println("Error reopening CSV file.");
        }
    }
}

void setup() {
  SPI.begin();
  Serial.begin(115200);
  Serial.setDebugOutput(false);
  delay(1000);
  if(!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println(F("SSD1306 allocation failed"));
    for(;;); // Don't proceed, loop forever
  }
  display.ssd1306_command(SSD1306_SETCONTRAST);
  display.ssd1306_command(10);
  esp_log_level_set("*", ESP_LOG_ERROR);
  Serial.print("Connecting to ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  connectedToWiFi = true;
  Serial.println("");
  Serial.println("WiFi connected");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());
  if (!SD.begin(chipSelect)) {
    Serial.println("Initialization of SD card failed!");      
    display.print("SD status: ");
    display.println(sdcardstatus ? "OK" : "Fail");
    sdcardstatus = false;
    return;
  }
  Serial.println("SD card initialized.");
  sdcardstatus = true;

  int fileNumber = 1;
  do {
    filename = "/O2CO2conc_" + String(fileNumber) + ".csv";
    fileNumber++;
  } while (SD.exists(filename));

  File file = SD.open(filename, FILE_WRITE);
  if (file) {
    file.println("Time,Slave A O2,Slave A CO2,Slave B O2,Slave B CO2,Slave C O2,Slave C CO2"); // Write CSV header
    file.close();
    Serial.print("Data will be saved to: ");
    Serial.println(filename);
    } else {
      Serial.println("Error opening new CSV file for writing");
    }

    server.begin(); // Start the server
    Serial.println("Server started");
    startTime = millis();  // Time in seconds since start
}

String formatTime(unsigned long elapsedMillis) {
    unsigned long hours = (elapsedMillis / (1000 * 60 * 60)) % 24;
    unsigned long minutes = (elapsedMillis / (1000 * 60)) % 60;
    unsigned long seconds = (elapsedMillis / 1000) % 60;

    char timeString[9]; // Format: HH:MM:SS
    snprintf(timeString, sizeof(timeString), "%02lu:%02lu:%02lu", hours, minutes, seconds);

    return String(timeString);
}

void loop() {
  WiFiClient client = server.available(); // Check if a client has connected
  reopenFileIfNeeded(); // Check and reopen the file if needed
  if (client) { // If a new client connects
    Serial.println("New client connected");
    String message = "";
    while (client.connected()) {
      while (client.available() > 0) {
        char c = client.read();
        message += c;
        }
    }
    if (message.length() > 0) {
      Serial.println("Received message: " + message);
      // Parse slave ID, O2, and CO2 data
      char slaveID = message.charAt(0);
      int firstComma = message.indexOf(',');
      int secondComma = message.indexOf(',', firstComma + 1);

      String o2Str = message.substring(firstComma + 1, secondComma);
      String co2Str = message.substring(secondComma + 1);

      unsigned long elapsedTime = millis() - startTime;
      String timeStr = formatTime(elapsedTime);

      Serial.println("Time: " + timeStr);
      Serial.println("Slave ID: " + String(slaveID));
      Serial.println("O2: " + o2Str);
      Serial.println("CO2: " + co2Str);

      display.clearDisplay();
      display.setTextSize(1);      // Normal 1:1 pixel scale
      display.setTextColor(SSD1306_WHITE); // Draw white text
      display.setCursor(0, 0);     // Start at top-left corner
      display.print("IP: ");
      display.println(WiFi.localIP());
      display.print("WiFi: ");
      display.println(connectedToWiFi ? "Connected" : "Disconnected");
      display.print("SD status: ");
      display.println(sdcardstatus ? "OK" : "Fail");
      display.println("Time: " + timeStr);
      display.println("Slave: " + String(slaveID));
      display.println("O2: " + o2Str);
      display.println("CO2: " + co2Str);
      display.display();
  

      String logEntry = timeStr;
      if (slaveID == 'A') {
        logEntry += "," + o2Str + "," + co2Str; // Slave A
      } else if (slaveID == 'B') {
          logEntry += ",,," + o2Str + "," + co2Str; // Slave B
      } else if (slaveID == 'C') {
          logEntry += ",,,,," + o2Str + "," + co2Str; // Slave C
      }
      dataBuffer += logEntry; // Add the log entry to the buffer

      if (dataBuffer.length() >= bufferSize) {
        writeBufferToFile(); // Write the buffer to the file if it exceeds the buffer size

        }
    }
        client.stop(); // Close the connection
        Serial.println("Client disconnected");
    }
}