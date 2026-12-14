# Estação meteorológica IoT (ESP32 + Vercel + Turso + ThingSpeak)

```
ESP32 ──HTTPS──> Vercel (/api/dados) ──┬──> Turso (histórico completo)
                                       └──> ThingSpeak (gráficos na nuvem)
Totem ──navegador──> Vercel (/ , /api/ultima, /api/historico) ──> Turso
```

O ESP32 fala só com a Vercel. A senha do Turso e a chave do ThingSpeak ficam nas variáveis de ambiente da Vercel e nunca vão para o ESP32 nem para o navegador.

## 1. Materiais e ligações

Todos os GND devem ficar ligados juntos.

| Sensor | Pino do sensor | Pino do ESP32 DevKit |
|---|---|---|
| BME280 (I2C) | VCC | 3V3 |
| | GND | GND |
| | SDA | GPIO21 |
| | SCL | GPIO22 |
| DHT22 | VCC | 3V3 |
| | DATA | GPIO4 (resistor de 10 kΩ entre DATA e 3V3, se o módulo não tiver) |
| | GND | GND |
| PMS7003 (placa adaptadora) | VCC | VIN (5 V) |
| | GND | GND |
| | TX | GPIO16 (RX2) |
| | RX | GPIO17 (TX2) |
| | SET | GPIO25 (opcional: liga e desliga o ventilador) |
| | RESET | sem ligação |
| MQ135 | VCC | VIN (5 V) |
| | GND | GND |
| | AO | divisor de tensão, depois GPIO34 |
| | DO | divisor de tensão, depois GPIO27 (opcional) |

### Divisor de tensão do MQ135 (obrigatório)

O MQ135 é alimentado com 5 V, e as saídas AO e DO podem chegar perto de 5 V. O GPIO do ESP32 suporta no máximo 3,3 V. Monte, para AO e também para DO:

```
AO ──[ 20 kΩ ]──┬── GPIO34
                │
             [ 10 kΩ ]
                │
               GND
```

Com isso o pino recebe 1/3 da tensão do módulo (no máximo cerca de 1,7 V). O firmware multiplica por 3 (`MQ135_FATOR_DIVISOR`). Se usar outros resistores, ajuste esse valor em `config.h`.

### Cuidados

- Use GPIO34 (ADC1) para o MQ135. Pinos ADC2 não funcionam com o Wi-Fi ligado.
- Alimente o ESP32 com fonte USB de pelo menos 1 A: o PMS7003 e o aquecedor do MQ135 consomem bastante.
- O aquecedor do MQ135 esquenta. Afaste o BME280 e o DHT22 do MQ135 e do ESP32, senão a temperatura medida sobe.
- Ajuste o resistor de carga `MQ135_RL_KOHM` conforme o seu módulo (muitos usam 10 kΩ; alguns, 1 kΩ).
- Em protótipo de aula, use só estes sensores de baixa tensão. Nada de ligar na tomada.

## 2. Firmware

1. Arduino IDE: instale o pacote de placas **esp32** (Espressif) e escolha **ESP32 Dev Module**.
2. Instale as bibliotecas: **Adafruit BME280 Library**, **Adafruit Unified Sensor**, **Adafruit BusIO**, **DHT sensor library** (Adafruit).
3. Abra `firmware/estacao_esp32/estacao_esp32.ino`.
4. Copie `config.example.h` para `config.h` e preencha Wi-Fi, `API_URL` e `DEVICE_TOKEN` (passo 5).
5. Envie para a placa e abra o Monitor Serial a 115200.

### Calibrar o MQ135

O MQ135 mede uma mistura de gases, e o valor em ppm é só uma estimativa para acompanhar variações.

1. Deixe o sensor ligado por várias horas em ar limpo e ventilado (o fabricante recomenda um pré-aquecimento longo na primeira vez; confira a ficha técnica).
2. Em `config.h`, coloque `MQ135_MODO_CALIBRACAO 1` e envie o firmware.
3. Quando o "R0 sugerido" se estabilizar, copie o valor para `MQ135_R0_KOHM`.
4. Volte `MQ135_MODO_CALIBRACAO` para `0` e envie de novo.

## 3. Banco Turso

```bash
turso auth login
turso db create estacao
turso db show estacao --url          # copie a URL (libsql://...)
turso db tokens create estacao       # copie o token
```

Crie `.env.local` a partir de `.env.example`, preencha `TURSO_DATABASE_URL` e `TURSO_AUTH_TOKEN`, e rode:

```bash
npm install
npm run migrate
```

A tabela `leituras` é criada a partir de `db/schema.sql`. Confira os comandos na documentação atual do Turso, pois a CLI muda.

## 4. ThingSpeak

1. Crie um canal e ative 8 campos com estes nomes:

| Campo | Conteúdo |
|---|---|
| Field 1 | Temperatura (BME280, °C) |
| Field 2 | Umidade (BME280, %) |
| Field 3 | Pressão (hPa) |
| Field 4 | PM2.5 (µg/m³) |
| Field 5 | PM10 (µg/m³) |
| Field 6 | Gases MQ135 (ppm estimado) |
| Field 7 | Temperatura (DHT22, °C) |
| Field 8 | Umidade (DHT22, %) |

2. Em **API Keys**, copie a **Write API Key**. O PM1.0 vai no campo "Status" de cada registro.
3. Conta gratuita: no mínimo 15 s entre envios. O firmware envia a cada 60 s. Confira os limites atuais do seu plano.

## 5. Vercel

1. Gere o token do ESP32:
   ```bash
   node -e "console.log(require('crypto').randomBytes(24).toString('hex'))"
   ```
2. Suba esta pasta para o GitHub e importe o repositório na Vercel (ou rode `vercel` na pasta). Preset: **Other**.
3. Em **Settings → Environment Variables**, cadastre: `TURSO_DATABASE_URL`, `TURSO_AUTH_TOKEN`, `DEVICE_TOKEN` e `THINGSPEAK_WRITE_KEY`. Opcionais: `DISPOSITIVO_PADRAO`, `RETENCAO_DIAS` (padrão 90).
4. Faça o deploy e coloque o endereço em `API_URL` no `config.h`.

### Testar sem o ESP32

```bash
curl -X POST https://SEU-PROJETO.vercel.app/api/dados \
  -H "Content-Type: application/json" \
  -H "X-Device-Token: SEU_TOKEN" \
  -d '{"dispositivo":"estacao-01","bme_temp":24.5,"bme_umid":55,"bme_pressao":1013,"pm1":4,"pm25":8,"pm10":12,"mq_ppm":520}'
```

Esperado: `{"ok":true,"id":1,"thingspeak":"enviado"}`. Depois abra `https://SEU-PROJETO.vercel.app/`.

## 6. Totem

Abra o endereço da Vercel em tela cheia. Exemplo com Chromium:

```bash
chromium-browser --kiosk --noerrdialogs --disable-infobars https://SEU-PROJETO.vercel.app/
```

Opções na URL: `?tema=escuro` ou `?tema=claro` força o tema; `?d=estacao-02` mostra outra estação. O painel se atualiza sozinho a cada 30 s e avisa se a estação ficar 10 min sem enviar dados.

## 7. Rotas da API

| Rota | Método | Uso |
|---|---|---|
| `/api/dados` | POST | ESP32 envia leituras (exige `X-Device-Token`) |
| `/api/ultima` | GET | Última leitura, média de 1 h e índice de qualidade do ar |
| `/api/historico?horas=24` | GET | Médias para os gráficos (1 a 168 h) |

## 8. Pontos de atenção

- **Índice de qualidade do ar:** usa a escala da EPA (EUA) com os limites de PM2.5 de 2024, aplicada à média da última hora. É indicativo, não oficial. Para o índice brasileiro, edite `lib/aqi.js`.
- **HTTPS no ESP32:** o protótipo usa `setInsecure()`, que não valida o certificado. Para produção, use `setCACert()`.
- **Leituras públicas:** `/api/ultima` e `/api/historico` não pedem login, porque o totem é público. Não guarde dados sensíveis nessa tabela.
- **Problemas comuns:** "BME280 não encontrado" (confira SDA/SCL e o endereço 0x76/0x77); "sem resposta do PMS7003" (TX e RX cruzados, ou alimentação de 5 V); HTTP 401 (token diferente do cadastrado na Vercel); HTTP 500 (variáveis do Turso erradas ou `npm run migrate` não executado).
