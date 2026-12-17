/*
  Estação meteorológica IoT - ESP32 (DevKit 30 pinos, ESP32-WROOM-32)

  Sensores:
    BME280  (I2C)   temperatura, umidade e pressão
    DHT22           temperatura e umidade (segunda medida, para comparar)
    PMS7003 (UART)  partículas PM1.0, PM2.5 e PM10
    MQ135           gases no ar (valor relativo, não é medidor calibrado de CO2)

  Caminho dos dados:
    ESP32 --HTTPS--> Vercel (/api/dados) --> Turso (banco) e ThingSpeak

  Bibliotecas (Gerenciador de Bibliotecas da Arduino IDE):
    Adafruit BME280 Library, Adafruit Unified Sensor, Adafruit BusIO,
    DHT sensor library (Adafruit)
  Placa: "ESP32 Dev Module" (pacote "esp32" da Espressif).
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <DHT.h>
#include <math.h>

#define WIFI_SSID  "PERIFERICOS"
#define WIFI_SENHA "PERIFERICOS"
// ---------- Servidor (Vercel) ----------
// Endereço da função que recebe as leituras.
#define API_URL "https://estacaoesp32.vercel.app/api/dados"
// Deve ser idêntico à variável DEVICE_TOKEN cadastrada na Vercel.
#define DEVICE_TOKEN "dd1b44f2cf9c7bc7a176fd44cf8fd4eaf281d83185fed086"
// Nome desta estação (letras, números, "-" e "_"). Útil se houver mais de uma.
#define ID_DISPOSITIVO "estacao-01"

// ---------- Pinos (ESP32 DevKit de 30 pinos) ----------
#define PIN_I2C_SDA   21   // BME280 SDA
#define PIN_I2C_SCL   22   // BME280 SCL
#define PIN_DHT        4   // DHT22 DATA
#define PIN_PMS_RX    16   // RX2 do ESP32  <- TX do PMS7003
#define PIN_PMS_TX    17   // TX2 do ESP32  -> RX do PMS7003
#define PIN_PMS_SET   25   // SET do PMS7003 (use -1 se não ligar este fio)
#define PIN_MQ135_AO  34   // AO do MQ135 (ADC1, passando pelo divisor de tensão)
#define PIN_MQ135_DO  27   // DO do MQ135 (passando pelo divisor de tensão)

// ---------- Ritmo das leituras ----------
#define INTERVALO_ENVIO_MS  60000UL  // 1 leitura por minuto (ThingSpeak grátis exige >= 15 s)
#define PMS_AQUECIMENTO_MS  30000UL  // tempo que o ventilador do PMS7003 roda antes de medir

// ---------- MQ135 ----------
#define MQ135_RL_KOHM        10.0    // resistor de carga do módulo (veja o valor impresso no resistor)
#define MQ135_VCC_MV       5000.0    // tensão que alimenta o MQ135 (VIN do ESP32, perto de 5 V)
#define MQ135_FATOR_DIVISOR   3.0    // divisor 20 kΩ + 10 kΩ: a tensão do pino é 1/3 da tensão do módulo
#define MQ135_R0_KOHM        76.63   // R0 em ar limpo. Troque pelo valor medido no modo de calibração.
#define MQ135_MODO_CALIBRACAO 0      // 1 = imprime o R0 sugerido no monitor serial
#define MQ135_PPM_REF       420.0    // CO2 do ar externo usado na cali

// ------------------------------------------------------------
// Objetos e estado
// ------------------------------------------------------------

#define PMS Serial2

Adafruit_BME280 bme;
DHT dht(PIN_DHT, DHT22);

bool bmeOk = false;
uint8_t falhasSeguidas = 0;

struct Leitura {
  float bmeTemp, bmeUmid, bmePressao;   // °C, %, hPa
  float dhtTemp, dhtUmid;               // °C, %
  float pm1, pm25, pm10;                // µg/m³
  float mqMv, mqRs, mqPpm;              // mV no módulo, kΩ, ppm estimado
  int   mqDo;                           // 0 = limite do módulo atingido (na maioria dos módulos)
};

struct PmsDados {
  uint16_t pm1, pm25, pm10;
  bool ok;
};

// ------------------------------------------------------------
// Wi-Fi
// ------------------------------------------------------------

bool conectarWiFi() {
  if (WiFi.status() == WL_CONNECTED) return true;

  Serial.print("Conectando ao Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_SENHA);

  uint32_t inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 20000UL) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Não foi possível conectar ao Wi-Fi.");
    return false;
  }

  Serial.print("Wi-Fi conectado. IP: ");
  Serial.print(WiFi.localIP());
  Serial.print("  RSSI: ");
  Serial.print(WiFi.RSSI());
  Serial.println(" dBm");
  return true;
}

// ------------------------------------------------------------
// PMS7003 (quadro de 32 bytes a 9600 baud)
// Bytes 10-15 trazem PM1.0, PM2.5 e PM10 "atmosféricos" (µg/m³).
// ------------------------------------------------------------

bool lerPMS(PmsDados &d, uint32_t timeoutMs) {
  d.ok = false;
  uint8_t buf[32];
  uint8_t idx = 0;
  uint32_t inicio = millis();

  while (millis() - inicio < timeoutMs) {
    while (PMS.available()) {
      uint8_t b = PMS.read();

      if (idx == 0) {
        if (b == 0x42) buf[idx++] = b;
        continue;
      }
      if (idx == 1) {
        if (b == 0x4D) buf[idx++] = b;
        else if (b != 0x42) idx = 0;
        continue;
      }

      buf[idx++] = b;
      if (idx == 32) {
        idx = 0;
        uint16_t soma = 0;
        for (uint8_t i = 0; i < 30; i++) soma += buf[i];
        uint16_t checksum = ((uint16_t)buf[30] << 8) | buf[31];
        uint16_t tamanho  = ((uint16_t)buf[2] << 8) | buf[3];

        if (tamanho == 28 && soma == checksum) {
          d.pm1  = ((uint16_t)buf[10] << 8) | buf[11];
          d.pm25 = ((uint16_t)buf[12] << 8) | buf[13];
          d.pm10 = ((uint16_t)buf[14] << 8) | buf[15];
          d.ok = true;   // continua lendo e guarda o quadro mais recente
        }
      }
    }
    delay(5);
  }
  return d.ok;
}

// ------------------------------------------------------------
// MQ135
// Rs = RL * (Vcc - Vao) / Vao      ppm ≈ 116,60 * (Rs/R0)^-2,769
// A curva é a usada nas bibliotecas populares para CO2. Serve para
// acompanhar a variação do ar, não como medida de laboratório.
// ------------------------------------------------------------

float lerMilivoltsMQ() {
  uint32_t soma = 0;
  for (uint8_t i = 0; i < 16; i++) {
    soma += analogReadMilliVolts(PIN_MQ135_AO);
    delay(5);
  }
  return soma / 16.0f;
}

void calcularMQ135(Leitura &l) {
  float vModulo = lerMilivoltsMQ() * MQ135_FATOR_DIVISOR;
  l.mqMv = vModulo;
  l.mqDo = digitalRead(PIN_MQ135_DO);

  if (vModulo < 100.0f || vModulo > MQ135_VCC_MV - 100.0f) {
    l.mqRs = NAN;
    l.mqPpm = NAN;
    return;
  }

  float rs = MQ135_RL_KOHM * (MQ135_VCC_MV - vModulo) / vModulo;
  float ppm = 116.6020682f * powf(rs / MQ135_R0_KOHM, -2.769034857f);
  if (ppm > 10000.0f) ppm = 10000.0f;

  l.mqRs = rs;
  l.mqPpm = ppm;

#if MQ135_MODO_CALIBRACAO
  float razaoRef = powf(MQ135_PPM_REF / 116.6020682f, -1.0f / 2.769034857f);
  Serial.print("[CALIBRAÇÃO] Rs = ");
  Serial.print(rs, 2);
  Serial.print(" kΩ  ->  R0 sugerido = ");
  Serial.print(rs / razaoRef, 2);
  Serial.println(" kΩ (use só após aquecer o sensor em ar limpo)");
#endif
}

// ------------------------------------------------------------
// Leitura de todos os sensores
// ------------------------------------------------------------

void lerSensores(Leitura &l) {
  l.bmeTemp = l.bmeUmid = l.bmePressao = NAN;
  l.dhtTemp = l.dhtUmid = NAN;
  l.pm1 = l.pm25 = l.pm10 = NAN;
  l.mqMv = l.mqRs = l.mqPpm = NAN;
  l.mqDo = digitalRead(PIN_MQ135_DO);

  // PMS7003: acorda o ventilador, espera estabilizar, lê e volta a dormir.
#if PIN_PMS_SET >= 0
  digitalWrite(PIN_PMS_SET, HIGH);
  Serial.println("PMS7003 aquecendo...");
  delay(PMS_AQUECIMENTO_MS);
#endif
  while (PMS.available()) PMS.read();   // descarta quadros antigos

  PmsDados p;
  if (lerPMS(p, 3000)) {
    l.pm1 = p.pm1;
    l.pm25 = p.pm25;
    l.pm10 = p.pm10;
  } else {
    Serial.println("Erro: sem resposta do PMS7003 (confira TX/RX e a alimentação de 5 V).");
  }
#if PIN_PMS_SET >= 0
  digitalWrite(PIN_PMS_SET, LOW);
#endif

  // BME280 (modo forçado: mede uma vez e descansa, esquenta menos)
  if (bmeOk && bme.takeForcedMeasurement()) {
    l.bmeTemp = bme.readTemperature();
    l.bmeUmid = bme.readHumidity();
    l.bmePressao = bme.readPressure() / 100.0f;
  } else {
    Serial.println("Erro ao ler o BME280.");
  }

  // DHT22
  l.dhtTemp = dht.readTemperature();
  l.dhtUmid = dht.readHumidity();
  if (isnan(l.dhtTemp) || isnan(l.dhtUmid)) {
    Serial.println("Erro ao ler o DHT22.");
  }

  // MQ135
  calcularMQ135(l);
}

// ------------------------------------------------------------
// JSON e envio
// ------------------------------------------------------------

static void addNum(String &s, const char *chave, float v, uint8_t casas) {
  if (s.length() > 1) s += ',';
  s += '"';
  s += chave;
  s += "\":";
  if (isnan(v) || isinf(v)) s += "null";
  else s += String(v, (unsigned int)casas);
}

String montarJson(const Leitura &l) {
  String s = "{";
  s += "\"dispositivo\":\"";
  s += ID_DISPOSITIVO;
  s += "\"";
  addNum(s, "bme_temp", l.bmeTemp, 2);
  addNum(s, "bme_umid", l.bmeUmid, 2);
  addNum(s, "bme_pressao", l.bmePressao, 2);
  addNum(s, "dht_temp", l.dhtTemp, 2);
  addNum(s, "dht_umid", l.dhtUmid, 2);
  addNum(s, "pm1", l.pm1, 0);
  addNum(s, "pm25", l.pm25, 0);
  addNum(s, "pm10", l.pm10, 0);
  addNum(s, "mq_mv", l.mqMv, 0);
  addNum(s, "mq_rs", l.mqRs, 2);
  addNum(s, "mq_ppm", l.mqPpm, 0);
  addNum(s, "mq_do", (float)l.mqDo, 0);
  addNum(s, "rssi", (float)WiFi.RSSI(), 0);
  addNum(s, "uptime_s", (float)(millis() / 1000UL), 0);
  s += "}";
  return s;
}

bool enviarDados(const Leitura &l) {
  if (!conectarWiFi()) return false;

  // setInsecure() não valida o certificado do servidor. Serve para o
  // protótipo; em produção, use setCACert() com o certificado raiz.
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient https;
  https.setTimeout(15000);

  if (!https.begin(client, API_URL)) {
    Serial.println("Falha ao iniciar a conexão HTTPS.");
    return false;
  }

  https.addHeader("Content-Type", "application/json");
  https.addHeader("X-Device-Token", DEVICE_TOKEN);

  String json = montarJson(l);
  Serial.print("JSON: ");
  Serial.println(json);

  int codigo = https.POST(json);
  Serial.print("HTTP: ");
  Serial.println(codigo);
  if (codigo > 0) {
    Serial.print("Resposta: ");
    Serial.println(https.getString());
  } else {
    Serial.println(HTTPClient::errorToString(codigo));
  }
  https.end();

  return codigo >= 200 && codigo < 300;
}

// ------------------------------------------------------------
// setup e loop
// ------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("==============================================");
  Serial.println(" ESTAÇÃO METEOROLÓGICA IoT");
  Serial.println(" ESP32 + BME280 + DHT22 + PMS7003 + MQ135");
  Serial.println("==============================================");

  // Pinos
  pinMode(PIN_MQ135_DO, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_MQ135_AO, ADC_11db);   // faixa até cerca de 3,1 V
#if PIN_PMS_SET >= 0
  pinMode(PIN_PMS_SET, OUTPUT);
  digitalWrite(PIN_PMS_SET, LOW);   // PMS7003 dormindo até a primeira leitura
#endif

  // PMS7003 na UART2
  PMS.begin(9600, SERIAL_8N1, PIN_PMS_RX, PIN_PMS_TX);

  // BME280 (endereço 0x76 ou 0x77, conforme o módulo)
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  bmeOk = bme.begin(0x76, &Wire) || bme.begin(0x77, &Wire);
  if (bmeOk) {
    bme.setSampling(Adafruit_BME280::MODE_FORCED,
                    Adafruit_BME280::SAMPLING_X1,   // temperatura
                    Adafruit_BME280::SAMPLING_X1,   // pressão
                    Adafruit_BME280::SAMPLING_X1,   // umidade
                    Adafruit_BME280::FILTER_OFF);
    if (bme.sensorID() == 0x58) {
      Serial.println("Aviso: o chip é um BMP280 (sem sensor de umidade), não um BME280.");
    }
    Serial.println("BME280 encontrado.");
  } else {
    Serial.println("BME280 não encontrado. Confira SDA/SCL e o endereço I2C.");
  }

  dht.begin();
  conectarWiFi();

  Serial.println("MQ135: o fabricante recomenda aquecer o sensor por muitas horas na primeira vez.");
  Serial.println("Sistema iniciado.");
}

void loop() {
  uint32_t inicioCiclo = millis();

  Leitura l;
  lerSensores(l);

  Serial.println();
  Serial.println("------------------------------");
  Serial.print("BME280: ");  Serial.print(l.bmeTemp, 1);  Serial.print(" °C, ");
  Serial.print(l.bmeUmid, 0);  Serial.print(" %, ");
  Serial.print(l.bmePressao, 1);  Serial.println(" hPa");
  Serial.print("DHT22:  ");  Serial.print(l.dhtTemp, 1);  Serial.print(" °C, ");
  Serial.print(l.dhtUmid, 0);  Serial.println(" %");
  Serial.print("PMS:    PM1.0=");  Serial.print(l.pm1, 0);
  Serial.print("  PM2.5=");  Serial.print(l.pm25, 0);
  Serial.print("  PM10=");   Serial.print(l.pm10, 0);  Serial.println(" µg/m³");
  Serial.print("MQ135:  ");  Serial.print(l.mqMv, 0);  Serial.print(" mV, ~");
  Serial.print(l.mqPpm, 0);  Serial.println(" ppm (estimativa)");
  Serial.println("------------------------------");

  if (enviarDados(l)) {
    falhasSeguidas = 0;
    Serial.println("✓ Leitura enviada.");
  } else {
    falhasSeguidas++;
    Serial.print("✗ Falha no envio (");
    Serial.print(falhasSeguidas);
    Serial.println(" seguidas).");
    if (falhasSeguidas >= 10) {
      Serial.println("Muitas falhas seguidas. Reiniciando.");
      delay(500);
      ESP.restart();
    }
  }

  uint32_t gasto = millis() - inicioCiclo;
  if (gasto < INTERVALO_ENVIO_MS) delay(INTERVALO_ENVIO_MS - gasto);
}
