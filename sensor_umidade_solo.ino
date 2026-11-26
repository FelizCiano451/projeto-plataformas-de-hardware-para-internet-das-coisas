#include <WiFi.h>
#include <PubSubClient.h>

// --- Configurações Wi-Fi ---
const char* WIFI_SSID     = "wifi";
const char* WIFI_PASSWORD = "senha-wifi";

// --- Configurações Adafruit IO (MQTT) ---
const char* AIO_SERVER    = "io.adafruit.com";
const int   AIO_PORT      = 1883;
const char* AIO_USERNAME  = "username";
const char* AIO_KEY       = "secret";
const char* AIO_FEED_KEY  = "umidade-solo"; // Nome/chave do feed criado no Adafruit IO

// --- Pinos e Calibração do Sensor Capacitivo v2.0 ---
const int PINO_SENSOR = 34;     // ADC1
const int VALOR_SECO  = 2900;   // Calibre ao ar livre / solo seco
const int VALOR_UMIDO = 1100;   // Calibre na água / solo úmido

// --- LED simulando a bomba d'água ---
const int PINO_LED_BOMBA        = 25;
const float LIMIAR_LIGAR_BOMBA  = 30.0; // Liga se umidade < 30%
const float LIMIAR_DESLIGAR     = 33.0; // Desliga ao atingir >= 33% (evita oscilar em 30%)
bool bombaLigada = false;

// --- Intervalo de publicação no Adafruit IO ---
const unsigned long INTERVALO_MS = 10000; // 10 segundos
unsigned long ultimaPublicacao = 0;

char topicoUmidade[128];
WiFiClient espClient;
PubSubClient mqttClient(espClient);

void conectarWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.print("Conectando ao Wi-Fi: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 20000) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWi-Fi conectado! IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\nFalha ao conectar no Wi-Fi.");
  }
}

void conectarMQTT() {
  if (WiFi.status() != WL_CONNECTED) {
    conectarWiFi();
  }

  while (!mqttClient.connected()) {
    if (WiFi.status() != WL_CONNECTED) {
      conectarWiFi();
      if (WiFi.status() != WL_CONNECTED) break;
    }

    Serial.print("Conectando ao Adafruit IO...");
    String clientId = "ESP32-Solo-" + String((uint32_t)ESP.getEfuseMac(), HEX);

    if (mqttClient.connect(clientId.c_str(), AIO_USERNAME, AIO_KEY)) {
      Serial.println(" conectado!");
    } else {
      Serial.print(" falhou (rc=");
      Serial.print(mqttClient.state());
      Serial.println("). Nova tentativa em 5s...");
      delay(5000);
    }
  }
}

float lerUmidadePercentual() {
  int leitura = analogRead(PINO_SENSOR);
  float percentual = (float)(VALOR_SECO - leitura) * 100.0 / (float)(VALOR_SECO - VALOR_UMIDO);

  if (percentual < 0.0) percentual = 0.0;
  if (percentual > 100.0) percentual = 100.0;

  return percentual;
}

void atualizarBombaLED(float umidade) {
  if (!bombaLigada && umidade < LIMIAR_LIGAR_BOMBA) {
    bombaLigada = true;
  } else if (bombaLigada && umidade >= LIMIAR_DESLIGAR) {
    bombaLigada = false;
  }

  digitalWrite(PINO_LED_BOMBA, bombaLigada ? HIGH : LOW);
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);

  pinMode(PINO_LED_BOMBA, OUTPUT);
  digitalWrite(PINO_LED_BOMBA, LOW);

  snprintf(topicoUmidade, sizeof(topicoUmidade), "%s/feeds/%s", AIO_USERNAME, AIO_FEED_KEY);

  mqttClient.setServer(AIO_SERVER, AIO_PORT);

  conectarWiFi();
  conectarMQTT();
}

void loop() {
  conectarWiFi();
  if (!mqttClient.connected()) {
    conectarMQTT();
  }
  mqttClient.loop();

  unsigned long agora = millis();
  if (agora - ultimaPublicacao >= INTERVALO_MS) {
    ultimaPublicacao = agora;

    float umidade = lerUmidadePercentual();
    atualizarBombaLED(umidade);

    Serial.print("Umidade: ");
    Serial.print(umidade, 1);
    Serial.print("% | Bomba (LED): ");
    Serial.println(bombaLigada ? "LIGADA" : "DESLIGADA");

    char payload[16];
    dtostrf(umidade, 1, 1, payload);

    if (mqttClient.connected()) {
      bool ok = mqttClient.publish(topicoUmidade, payload);
      Serial.print("Publicado em ");
      Serial.print(topicoUmidade);
      Serial.print(" -> ");
      Serial.print(payload);
      Serial.println(ok ? " [OK]" : " [ERRO]");
    }
  }
}