-- Tabela de leituras da estação. Um registro por envio do ESP32.
CREATE TABLE IF NOT EXISTS leituras (
  id            INTEGER PRIMARY KEY AUTOINCREMENT,
  dispositivo   TEXT    NOT NULL DEFAULT 'estacao-01',
  ts            INTEGER NOT NULL DEFAULT (CAST(strftime('%s','now') AS INTEGER)), -- segundos desde 1970 (UTC)
  bme_temp      REAL,     -- °C
  bme_umid      REAL,     -- %
  bme_pressao   REAL,     -- hPa
  dht_temp      REAL,     -- °C
  dht_umid      REAL,     -- %
  pm1           REAL,     -- µg/m³
  pm25          REAL,     -- µg/m³
  pm10          REAL,     -- µg/m³
  mq_mv         REAL,     -- mV na saída AO do módulo
  mq_rs         REAL,     -- kΩ
  mq_ppm        REAL,     -- estimativa (CO2 equivalente)
  mq_do         INTEGER,  -- saída digital do módulo
  rssi          INTEGER,  -- dBm
  uptime_s      INTEGER,
  thingspeak_id INTEGER   -- entry_id devolvido pelo ThingSpeak (nulo se não enviado)
);

CREATE INDEX IF NOT EXISTS idx_leituras_disp_ts ON leituras (dispositivo, ts DESC);
