/*********
  Rui Santos
  Complete project details at https://RandomNerdTutorials.com/esp32-lora-sensor-web-server/

  Permission is hereby granted, free of charge, to any person obtaining a copy
  of this software and associated documentation files.

  The above copyright notice and this permission notice shall be included in all
  copies or substantial portions of the Software.
*********/

#include "heltec.h"

// Import Wi-Fi library
#include <WiFi.h>
// AJOUT : connexion WPA2 Entreprise (Wi-Fi de l'ecole)
#include "esp_wifi.h"
#include "esp_wpa2.h"
#include "ESPAsyncWebServer.h"

#include <SPIFFS.h>

//Libraries for LoRa
#include <SPI.h>
//#include <LoRa.h>

//Libraries for OLED Display
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// Libraries to get time from NTP Server
#include <NTPClient.h>
#include <WiFiUdp.h>

//define the pins used by the LoRa transceiver module
#define SCK 5
#define MISO 19
#define MOSI 27
#define SS 18
#define RST 14
#define DIO0 26

//433E6 for Asia
//866E6 for Europe
//915E6 for North America
#define BAND 868E6
#define LORA_ADDRESS (byte)0x1
#define LORA_SENS_ADDRESS (byte)0x2

//OLED pins
#define OLED_SDA 4
#define OLED_SCL 15 
#define OLED_RST 16
#define SCREEN_WIDTH 128 // OLED display width, in pixels
#define SCREEN_HEIGHT 64 // OLED display height, in pixels

// Requete pour la temperature min
#define TEMPERATURE_MIN "TemperatureMin"

// AJOUT : identifiants du Wi-Fi de l'ecole (WPA2 Entreprise)
// A remplir avant de compiler. Ne pas remettre le code avec vos vrais identifiants.
const char* ssid = "NOM_DU_WIFI_ECOLE";
#define EAP_IDENTITY "NUMERO_ETUDIANT"
#define EAP_USERNAME "NUMERO_ETUDIANT"
#define EAP_PASSWORD "MOT_DE_PASSE_PORTAIL"

// Define NTP Client to get time
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP);

// Variables to save date and time
String formattedDate;
String day;
String hour;
String timestamp;


// Initialize variables to get and save LoRa data
int rssi;
String loraMessage;
String loraMessageOut;
bool newMessage = false;
bool newMessageOut = false;

// AJOUT : memoriser la derniere reception du capteur pour programmer le downlink.
unsigned long lastSensorMessageTime = 0;
struct TemperatureData {
  float temperature;
  float humidity;
  float pressure;
} temperatureData;

String readingID;

// Create AsyncWebServer object on port 80
AsyncWebServer server(80);

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RST);

// Replaces placeholder with DHT values
String processor(const String& var){
   //Serial.println(var);
    if(var == "TEMPERATURE"){
    return String(temperatureData.temperature);
  }
  else if(var == "HUMIDITY"){
    return String(temperatureData.humidity);
  }
  else if(var == "PRESSURE"){
    return String(temperatureData.pressure);
  }
  else if(var == "TIMESTAMP"){
    return timestamp;
  }
  else if (var == "RSSI"){
    return String(rssi);
  }
  return String();
}

//Initialize OLED display
void startOLED(){
  //reset OLED display via software
  pinMode(OLED_RST, OUTPUT);
  digitalWrite(OLED_RST, LOW);
  delay(20);
  digitalWrite(OLED_RST, HIGH);

  //initialize OLED
  Wire.begin(OLED_SDA, OLED_SCL);
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3c, false, false)) { // Address 0x3C for 128x32
    Serial.println(F("SSD1306 allocation failed"));
    for(;;); // Don't proceed, loop forever
  }
  display.clearDisplay();
  display.setTextColor(WHITE);
  display.setTextSize(1);
  display.setCursor(0,0);
  display.print("LORA SENDER");
}

void connectWiFi(){
  // Connect to Wi-Fi network with SSID and password
  Serial.print("Connecting to ");
  Serial.println(ssid);
  // AJOUT : authentification WPA2 Entreprise (numero etudiant + mot de passe)
  WiFi.disconnect(true);
  WiFi.mode(WIFI_STA);
  esp_wifi_sta_wpa2_ent_set_identity((uint8_t*)EAP_IDENTITY, strlen(EAP_IDENTITY));
  esp_wifi_sta_wpa2_ent_set_username((uint8_t*)EAP_USERNAME, strlen(EAP_USERNAME));
  esp_wifi_sta_wpa2_ent_set_password((uint8_t*)EAP_PASSWORD, strlen(EAP_PASSWORD));
  esp_wifi_sta_wpa2_ent_enable();
  WiFi.begin(ssid);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  // Print local IP address and start web server
  Serial.println("");
  Serial.println("WiFi connected.");
  Serial.println("IP address: ");
  Serial.println(WiFi.localIP());
  display.setCursor(0,20);
  display.print("Access web server at: ");
  display.setCursor(0,30);
  display.print(WiFi.localIP());
  display.display();
}

// Function to get date and time from NTPClient
void getTimeStamp() {
  while(!timeClient.update()) {
    timeClient.forceUpdate();
  }
  // The formattedDate comes with the following format:
  // 2018-05-28T16:00:13Z
  // We need to extract date and time
  formattedDate = timeClient.getFormattedTime();
  Serial.println(formattedDate);

  // Extract date
  int splitT = formattedDate.indexOf("T");
  day = formattedDate.substring(0, splitT);
  // Serial.println(day);
  // Extract time
  hour = formattedDate.substring(splitT+1, formattedDate.length()-1);
  // Serial.println(hour);
  timestamp = day + " " + hour;
}

void decodeMessage(){
  // CORRECTION : le message contient deux separateurs ';' et trois valeurs.
  int temperatureIndex = loraMessage.indexOf(';');
  int humidityIndex = loraMessage.indexOf(';', temperatureIndex + 1);

  if (temperatureIndex < 0 || humidityIndex < 0) {
    Serial.println("Format de message LoRa invalide.");
    return;
  }

  String temperatureStr = loraMessage.substring(0, temperatureIndex);
  String humidityStr = loraMessage.substring(temperatureIndex + 1, humidityIndex);
  String pressureStr = loraMessage.substring(humidityIndex + 1);

  temperatureData.temperature = temperatureStr.toFloat();
  temperatureData.humidity = humidityStr.toFloat();
  temperatureData.pressure = pressureStr.toFloat();

  // CORRECTION : lire le RSSI avant de l'afficher.
  rssi = LoRa.packetRssi();

  Serial.printf("Temperature: %.2f\nHumidity: %.2f\nPressure: %.2f\n", 
  temperatureData.temperature, 
  temperatureData.humidity, 
  temperatureData.pressure);

  Serial.print("With RSSI ");
  Serial.println(rssi);
}

void sendMessage(byte dest, String message){
  digitalWrite(BUILTIN_LED, HIGH);
  LoRa.beginPacket();
  LoRa.write(dest);
  LoRa.write(LORA_ADDRESS);
  LoRa.write(message.length());
  LoRa.print(message);
  LoRa.endPacket();
  digitalWrite(BUILTIN_LED, LOW);
  LoRa.receive();
}

void onReceive(int packetSize){
  digitalWrite(BUILTIN_LED, HIGH);
  if (packetSize == 0) return;

  int recipient = LoRa.read();
  byte sender = LoRa.read();
  byte incomingLength = LoRa.read();

  String incoming = "";

  while (LoRa.available()){
    incoming += (char)LoRa.read();
  }

  digitalWrite(BUILTIN_LED, LOW);

  if (incomingLength != incoming.length()){
    return;
  }

  // CORRECTION : accepter uniquement les messages du capteur destines au serveur.
  if ((recipient != LORA_ADDRESS && recipient != 0xFF) || sender != LORA_SENS_ADDRESS){
    return;
  }

  loraMessage = incoming;
  newMessage = true;
}

void setupLoRa(){
  if(!LoRa.begin(BAND, true)){
    Serial.println("Lora setup failed...");
    while(1) delay(10);
  }
  LoRa.onReceive(onReceive);
  LoRa.receive();
  Serial.println("LoRa setup finished");
}

void setup() { 
  // Initialize Serial Monitor
  Serial.begin(115200);
  pinMode(BUILTIN_LED, OUTPUT);
  startOLED();
  setupLoRa();
  connectWiFi();

  if(!SPIFFS.begin()){
    Serial.println("An Error has occurred while mounting SPIFFS");
    return;
  }
  // Route for root / web page
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(SPIFFS, "/index.html", String(), false, processor);
  });
  server.on("/jquery-1.4.4.min.js", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(SPIFFS, "/jquery-1.4.4.min.js", "text/javascript");
  });
  server.on("/smartslider.js", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(SPIFFS, "/smartslider.js", "text/javascript");
  });
  server.on("/smartslider.css", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(SPIFFS, "/smartslider.css", "text/css");
  });
  server.on("/gradient_red.jpg", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(SPIFFS, "/gradient_red.jpg", "image/jpg");
  });
  server.on("/tracker_simple.png", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(SPIFFS, "/tracker_simple.png", "image/png");
  });

  server.on("/temperature", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/plain", String(temperatureData.temperature).c_str());
  });
  server.on("/humidity", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/plain", String(temperatureData.humidity).c_str());
  });
  server.on("/pressure", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/plain", String(temperatureData.pressure).c_str());
  });
  server.on("/timestamp", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/plain", timestamp.c_str());
  });
  server.on("/rssi", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/plain", String(rssi).c_str());
  });
  server.on("/winter", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(SPIFFS, "/winter.jpg", "image/jpg");
  });

  // Route pour recevoir le seuil d'alarme choisi sur la page Web
  // AJOUT : le message est construit au format exact demande par la consigne.
  server.on("/setTemperatureAlarm", HTTP_GET, [](AsyncWebServerRequest *request){

    if (request->hasParam(TEMPERATURE_MIN)) {

        int temperatureMin = request->getParam(TEMPERATURE_MIN)->value().toInt();

        loraMessageOut = "TemperatureAlarm :" + String(temperatureMin);
        newMessageOut = true;

        Serial.print("Nouveau seuil d'alarme : ");
        Serial.println(loraMessageOut);

        request->send(200, "text/plain", "Temperature alarm updated");
    }
    else {
        request->send(400, "text/plain", "Missing temperature parameter");
    }

  });

  // Start server
  server.begin();

  // Initialize a NTPClient to get time
  timeClient.begin();
  // Set offset time in seconds to adjust for your timezone, for example:
  // GMT +1 = 3600
  // GMT +8 = 28800
  // GMT -1 = -3600
  // GMT 0 = 0
  timeClient.setTimeOffset(0);
}

void loop() {
  // Reception des mesures du capteur
  if (newMessage){
    Serial.print("New message: ");
    Serial.println(loraMessage);
    decodeMessage();

    // AJOUT : noter l'instant de reception de la derniere mesure.
    // Le capteur vient de terminer son emission et repasse en reception.
    lastSensorMessageTime = millis();

    newMessage = false;
  }

  // AJOUT : transmettre le seuil uniquement apres une mesure du capteur.
  // Le delai laisse au capteur le temps de repasser en mode reception.
  // La fenetre de 800 ms evite d'envoyer le message juste avant
  // la prochaine emission periodique du capteur.
  if (newMessageOut &&
      lastSensorMessageTime > 0 &&
      (millis() - lastSensorMessageTime >= 150) &&
      (millis() - lastSensorMessageTime <= 800)) {

    Serial.println("Sending Min Temp update...");
    Serial.print("Downlink: ");
    Serial.println(loraMessageOut);

    sendMessage(LORA_SENS_ADDRESS, loraMessageOut);
    newMessageOut = false;
  }

  delay(10);
}


