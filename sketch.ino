#include <WiFi.h>
#include "ThingSpeak.h"
#include <DHT.h>

// --- Configuration ---
#define DHTPIN 4
#define DHTTYPE DHT22

#define POT_WATER 35
#define POT_OXYGEN 32
#define POT_PH 34

// Majority vote length for stable stage prediction
#define STAGE_VOTE_N 3

// WiFi Credentials for Wokwi Virtual Router
const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";

// ThingSpeak Channel Details
unsigned long myChannelNumber = 3406492; // Replace with your actual Channel ID number
const char* myWriteAPIKey = "M5BG7L0LC9BQWRRK"; // Paste your Write API Key here

// --- Objects ---
DHT dht(DHTPIN, DHTTYPE);
WiFiClient client;

// Ring buffer history for raw predictions
int stageHistory[STAGE_VOTE_N] = {1, 1, 1};
uint8_t stageHistoryIdx = 0;

String stageNameFromStage(int s) {
  switch (s) {
    case 3: return "🎉 Full Flower Blooming State!";
    case 2: return "🌸 Budding Stage Initiated";
    default: return "Vegetative Growing Phase";
  }
}

int majorityVoteStage() {
  int c1 = 0, c2 = 0, c3 = 0;
  for (int i = 0; i < STAGE_VOTE_N; i++) {
    if (stageHistory[i] == 1) c1++;
    else if (stageHistory[i] == 2) c2++;
    else if (stageHistory[i] == 3) c3++;
  }

  if (c3 >= c2 && c3 >= c1) return 3;
  if (c2 >= c1) return 2;
  return 1;
}

void setup() {
  Serial.begin(115200);
  pinMode(POT_WATER, INPUT);
  pinMode(POT_OXYGEN, INPUT);
  pinMode(POT_PH, INPUT);

  dht.begin();

  // Connect to Virtual WiFi
  Serial.print("Connecting to Wokwi WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected to internet!");

  ThingSpeak.begin(client);
}

void loop() {
  // 1. Read Sensor Data
  float temp = dht.readTemperature();

  // Wokwi ADCs read up to 4095. Let's convert them to readable metrics.
  float waterLevel = (analogRead(POT_WATER) / 4095.0) * 100.0; // 0 to 100%
  float oxygen = (analogRead(POT_OXYGEN) / 4095.0) * 12.0;    // 0 to 12 mg/L
  float phVal = (analogRead(POT_PH) / 4095.0) * 14.0;         // 0 to 14 pH

  // Check if sensor reading failed
  if (isnan(temp)) {
    Serial.println("Failed to read from DHT sensor!");
    return;
  }

  // 2. Plant Stage Prediction Logic (raw)
  int rawPlantStage = 1; // Default: 1 = Growing Phase

  // Example Botanical rule engine based on optimal blooming values
  if (waterLevel > 60.0 && temp >= 24.0 && temp <= 29.0 && phVal >= 5.5 && phVal <= 6.5) {
    rawPlantStage = 3; // Ideal conditions met for full blooming flowers
  } 
  else if (waterLevel > 40.0 && temp >= 20.0 && phVal >= 5.0) {
    rawPlantStage = 2; // Medium tracking rules indicating structural budding
  }

  // Update history ring buffer
  stageHistory[stageHistoryIdx] = rawPlantStage;
  stageHistoryIdx = (stageHistoryIdx + 1) % STAGE_VOTE_N;

  // Stabilized prediction
  int plantStage = majorityVoteStage();
  String stageName = stageNameFromStage(plantStage);

  // Print diagnostics to Local Serial Monitor Window
  Serial.println("\n--- Current Metrics ---");
  Serial.printf("Temp: %.1f°C | Water: %.1f%% | O2: %.1f mg/L | pH: %.1f\n", temp, waterLevel, oxygen, phVal);
  Serial.printf("Raw Prediction: %d (%s) | Stabilized Prediction: %d (%s)\n",
                rawPlantStage, stageNameFromStage(rawPlantStage).c_str(),
                plantStage, stageName.c_str());

  // 3. Update ThingSpeak Fields
  ThingSpeak.setField(1, temp);
  ThingSpeak.setField(2, waterLevel);
  ThingSpeak.setField(3, oxygen);
  ThingSpeak.setField(4, phVal);
  ThingSpeak.setField(5, plantStage); // Send stabilized numerical prediction state to cloud

  // Write variables out to cloud server
  int responseCode = ThingSpeak.writeFields(myChannelNumber, myWriteAPIKey);

  if (responseCode == 200) {
    Serial.println("Cloud Sync Successful!");
  } else {
    Serial.println("Error updating cloud. HTTP Code: " + String(responseCode));
  }

  // ThingSpeak limits public cloud updates to once every 15-20 seconds
  delay(20000);
}

