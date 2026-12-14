// POST /api/dados  <- ESP32 (cabeçalho X-Device-Token)
import { timingSafeEqual } from "node:crypto";
import { db } from "../lib/db.js";
import { enviarThingSpeak } from "../lib/thingspeak.js";
import { nomeDispositivo } from "../lib/util.js";

const LIMITES = {
  bme_temp: [-40, 85],
  bme_umid: [0, 100],
  bme_pressao: [300, 1100],
  dht_temp: [-40, 80],
  dht_umid: [0, 100],
  pm1: [0, 1000],
  pm25: [0, 1000],
  pm10: [0, 1500],
  mq_mv: [0, 5000],
  mq_rs: [0, 100000],
  mq_ppm: [0, 10000],
};

function tokenValido(recebido) {
  const esperado = process.env.DEVICE_TOKEN || "";
  if (!esperado || typeof recebido !== "string") return false;
  const a = Buffer.from(recebido);
  const b = Buffer.from(esperado);
  return a.length === b.length && timingSafeEqual(a, b);
}

function numero(v, [min, max]) {
  return typeof v === "number" && Number.isFinite(v) && v >= min && v <= max ? v : null;
}

function inteiro(v, min, max) {
  return Number.isInteger(v) && v >= min && v <= max ? v : null;
}

export default async function handler(req, res) {
  if (req.method !== "POST") {
    res.setHeader("Allow", "POST");
    return res.status(405).json({ erro: "Use POST." });
  }
  if (!tokenValido(req.headers["x-device-token"])) {
    return res.status(401).json({ erro: "Token do dispositivo inválido." });
  }

  let corpo = req.body;
  if (typeof corpo === "string") {
    try { corpo = JSON.parse(corpo); } catch { corpo = null; }
  }
  if (!corpo || typeof corpo !== "object") {
    return res.status(400).json({ erro: "Envie um JSON com as leituras." });
  }

  const d = {};
  for (const [campo, faixa] of Object.entries(LIMITES)) d[campo] = numero(corpo[campo], faixa);
  d.mq_do = inteiro(corpo.mq_do, 0, 1);
  d.rssi = inteiro(corpo.rssi, -120, 0);
  d.uptime_s = inteiro(corpo.uptime_s, 0, 2 ** 31);
  const dispositivo = nomeDispositivo(corpo.dispositivo);

  const temMedida = Object.keys(LIMITES).some((c) => d[c] != null);
  if (!temMedida) {
    return res.status(400).json({ erro: "Nenhuma leitura válida no corpo da requisição." });
  }

  try {
    // O ThingSpeak grátis aceita 1 envio a cada 15 s; pula se o último foi há menos de 16 s.
    const ult = await db.execute({
      sql: `SELECT CAST(strftime('%s','now') AS INTEGER) - MAX(ts) AS seg
            FROM leituras WHERE dispositivo = ?`,
      args: [dispositivo],
    });
    const seg = ult.rows[0]?.seg;
    const podeEnviar = seg == null || seg >= 16;
    const ts = podeEnviar ? await enviarThingSpeak(d) : { status: "ignorado", id: null };

    const r = await db.execute({
      sql: `INSERT INTO leituras
              (dispositivo, bme_temp, bme_umid, bme_pressao, dht_temp, dht_umid,
               pm1, pm25, pm10, mq_mv, mq_rs, mq_ppm, mq_do, rssi, uptime_s, thingspeak_id)
            VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)`,
      args: [
        dispositivo, d.bme_temp, d.bme_umid, d.bme_pressao, d.dht_temp, d.dht_umid,
        d.pm1, d.pm25, d.pm10, d.mq_mv, d.mq_rs, d.mq_ppm, d.mq_do, d.rssi, d.uptime_s, ts.id,
      ],
    });

    // Limpeza ocasional de leituras antigas (cerca de 1 em cada 100 envios).
    if (Math.random() < 0.01) {
      const dias = Math.max(1, Number(process.env.RETENCAO_DIAS) || 90);
      await db.execute({
        sql: "DELETE FROM leituras WHERE ts < CAST(strftime('%s','now') AS INTEGER) - ?",
        args: [dias * 86400],
      });
    }

    return res.status(201).json({
      ok: true,
      id: Number(r.lastInsertRowid),
      thingspeak: ts.status,
    });
  } catch (e) {
    console.error("Erro em /api/dados:", e);
    return res.status(500).json({ erro: "Não foi possível gravar a leitura no banco." });
  }
}
