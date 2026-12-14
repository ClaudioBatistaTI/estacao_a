// ============================================================
// Copie este arquivo para "config.h" (na mesma pasta) e preencha.
// Não publique o config.h no GitHub: ele guarda senha e token.
// ============================================================
#pragma once

// ---------- Wi-Fi (o ESP32 só conecta em redes 2,4 GHz) ----------
#define WIFI_SSID  "NOME_DA_REDE"
#define WIFI_SENHA "SENHA_DA_REDE"

// ---------- Servidor (Vercel) ----------
// Endereço da função que recebe as leituras.
#define API_URL "https://SEU-PROJETO.vercel.app/api/dados"
// Deve ser idêntico à variável DEVICE_TOKEN cadastrada na Vercel.
#define DEVICE_TOKEN "COLE_AQUI_O_DEVICE_TOKEN"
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
#define MQ135_PPM_REF       420.0    // CO2 do ar externo usado na calibração (ppm)
