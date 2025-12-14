#include <Arduino.h>
#include <Wire.h>
#include <DFRobot_BloodOxygen_S.h>
#include <WiFi.h>
#include <PubSubClient.h>



const char* WIFI_SSID = "iot";         
const char* WIFI_PASSWORD = "iotisis;"; 
const char* MQTT_SERVER = "172.18.32.45";     
const int MQTT_PORT = 1883;
const char* MQTT_TOPIC = "health/sen0518";
const char* DEVICE_ID = "SEN0518_01";


#define SDA_PIN 21  
#define SCL_PIN 22  
#define I2C_ADDRESS 0x57

WiFiClient espClient;
PubSubClient mqttClient(espClient);
DFRobot_BloodOxygen_S_I2C sensor(&Wire, I2C_ADDRESS);


unsigned long lastPublish = 0;
const unsigned long PUBLISH_INTERVAL = 2000; 
bool sensorInitialized = false;
int reconnectAttempts = 0;


void printSeparator() {
  Serial.println("=====================================");
}



void setupWiFi() {
  Serial.println();
  printSeparator();
  Serial.println("🌐 CONNEXION WIFI");
  printSeparator();
  Serial.print("SSID: ");
  Serial.println(WIFI_SSID);
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  Serial.println();
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("✅ WiFi connecté !");
    Serial.print("   IP: ");
    Serial.println(WiFi.localIP());
    Serial.print("   Signal: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
  } else {
    Serial.println("❌ Échec connexion WiFi");
    Serial.println("⚠️  Mode local uniquement");
  }
}


void reconnectMQTT() {
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }
  
  if (!mqttClient.connected() && reconnectAttempts < 3) {
    Serial.print("🔄 Connexion MQTT...");
    
    String clientId = "ESP32_";
    clientId += String(DEVICE_ID);
    clientId += "_";
    clientId += String(random(0xffff), HEX);
    
    if (mqttClient.connect(clientId.c_str())) {
      Serial.println(" ✅ Connecté !");
      reconnectAttempts = 0;
    } else {
      Serial.print(" ❌ Échec (rc=");
      Serial.print(mqttClient.state());
      Serial.println(")");
      reconnectAttempts++;
      delay(2000);
    }
  }
}


bool setupSensor() {
  printSeparator();
  Serial.println("🔧 INITIALISATION CAPTEUR SEN0518");
  printSeparator();
  
  // Configuration I2C
  Wire.begin(SDA_PIN, SCL_PIN);
  Serial.print("I2C configuré: SDA=GPIO");
  Serial.print(SDA_PIN);
  Serial.print(" (D/T), SCL=GPIO");
  Serial.print(SCL_PIN);
  Serial.println(" (C/R)");
  
  // Test I2C Scanner
  Serial.println("\n🔍 Scan I2C...");
  Wire.beginTransmission(I2C_ADDRESS);
  byte error = Wire.endTransmission();
  
  if (error == 0) {
    Serial.print("✅ Dispositif trouvé à 0x");
    Serial.println(I2C_ADDRESS, HEX);
  } else {
    Serial.println("❌ Aucun dispositif trouvé !");
    Serial.println("\n🔧 Vérifiez:");
    Serial.println("   1. Câblage VCC, GND, C/R, D/T");
    Serial.println("   2. Alimentation 3.3V ou 5V");
    Serial.println("   3. Connexions fermes");
    return false;
  }
  
  // Initialisation du capteur
  Serial.println("\n⏳ Initialisation du capteur...");
  int attempts = 0;
  while (!sensor.begin() && attempts < 10) {
    Serial.print(".");
    delay(1000);
    attempts++;
  }
  
  if (attempts >= 10) {
    Serial.println("\n❌ Échec initialisation capteur");
    return false;
  }
  
  Serial.println("\n✅ Capteur initialisé !");
  
  // Démarrer la collecte
  sensor.sensorStartCollect();
  Serial.println("✅ Collecte de données démarrée");
  
  return true;
}


void publishData(int16_t heartRate, int16_t spo2) {
  if (!mqttClient.connected()) {
    return;
  }
  
  // Construction JSON
  String payload = "{";
  payload += "\"heartRate\":" + String(heartRate) + ",";
  payload += "\"spo2\":" + String(spo2) + ",";
  payload += "\"timestamp\":" + String(millis()) + ",";
  payload += "\"deviceId\":\"" + String(DEVICE_ID) + "\",";
  payload += "\"rssi\":" + String(WiFi.RSSI());
  payload += "}";
  
  // Publication
  if (mqttClient.publish(MQTT_TOPIC, payload.c_str())) {
    Serial.println("   📡 Publié sur MQTT");
  } else {
    Serial.println("   ❌ Échec publication MQTT");
  }
}


void displayData(int16_t heartRate, int16_t spo2, bool valid) {
  Serial.println("\n┌─────────────────────────────┐");
  
  if (valid) {
    // Fréquence cardiaque
    Serial.print("│ ❤️  FC:   ");
    Serial.print(heartRate);
    Serial.print(" BPM");
    
    // Alertes FC
    if (heartRate < 60) {
      Serial.print(" ⚠️ BAS");
    } else if (heartRate > 100) {
      Serial.print(" ⚠️ ÉLEVÉ");
    } else {
      Serial.print(" ✓");
    }
    
    // Espaces pour alignement
    int spaces = 13 - String(heartRate).length();
    for (int i = 0; i < spaces; i++) Serial.print(" ");
    Serial.println("│");
    
    // SpO2
    Serial.print("│ 🫁 SpO2: ");
    Serial.print(spo2);
    Serial.print(" %");
    
    // Alertes SpO2
    if (spo2 < 90) {
      Serial.print("  🚨 CRITIQUE");
    } else if (spo2 < 95) {
      Serial.print("  ⚠️ BAS");
    } else {
      Serial.print("  ✓");
    }
    
    // Espaces pour alignement
    spaces = 15 - String(spo2).length();
    for (int i = 0; i < spaces; i++) Serial.print(" ");
    Serial.println("│");
    
  } else {
    Serial.println("│ ⚠️  Placez votre doigt      │");
    Serial.println("│     sur le capteur          │");
  }
  
  Serial.println("└─────────────────────────────┘");
}


void setup() {
  // Initialiser Serial
  Serial.begin(115200);
  delay(2000);
  
  Serial.println("\n\n");
  printSeparator();
  Serial.println("   🏥 DFROBOT SEN0518");
  Serial.println("   Heart Rate & Oximeter");
  printSeparator();
  
  // Initialiser le capteur
  sensorInitialized = setupSensor();
  
  if (!sensorInitialized) {
    Serial.println("\n❌ ERREUR FATALE: Capteur non initialisé");
    Serial.println("⚠️  Le programme continue en mode debug");
  }
  
  // Initialiser WiFi
  setupWiFi();
  
  // Configurer MQTT
  if (WiFi.status() == WL_CONNECTED) {
    mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
    Serial.print("\n✅ MQTT configuré: ");
    Serial.print(MQTT_SERVER);
    Serial.print(":");
    Serial.println(MQTT_PORT);
  }
  
  printSeparator();
  Serial.println("✅ SYSTÈME PRÊT");
  printSeparator();
  Serial.println();
}

void loop() {
  // Gestion MQTT
  if (WiFi.status() == WL_CONNECTED) {
    if (!mqttClient.connected()) {
      reconnectMQTT();
    }
    mqttClient.loop();
  }
  
  // Lecture des données si capteur initialisé
  if (sensorInitialized) {
    sensor.getHeartbeatSPO2();
    
    // Publication périodique
    if (millis() - lastPublish >= PUBLISH_INTERVAL) {
      lastPublish = millis();
      
      int16_t heartRate = sensor._sHeartbeatSPO2.Heartbeat;
      int16_t spo2 = sensor._sHeartbeatSPO2.SPO2;
      
      // Vérifier validité des données
      bool validData = (heartRate > 0 && heartRate < 255 && spo2 > 0 && spo2 <= 100);
      
      // Afficher les données
      displayData(heartRate, spo2, validData);
      
      // Publier si valide
      if (validData) {
        publishData(heartRate, spo2);
      }
    }
  } else {
    // Mode debug si capteur non initialisé
    if (millis() - lastPublish >= 5000) {
      lastPublish = millis();
      Serial.println("⚠️  Capteur non disponible - Vérifiez le câblage");
    }
  }
  
  delay(100);
}