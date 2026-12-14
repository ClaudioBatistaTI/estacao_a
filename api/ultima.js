// GET /api/ultima?d=estacao-01  -> última leitura, médias de 1 h e índice de qualidade do ar
import { db } from "../lib/db.js";
import { iqa } from "../lib/aqi.js";
import { nomeDispositivo } from "../lib/util.js";

export default async function handler(req, res) {
  if (req.method !== "GET") {
    res.setHeader("Allow", "GET");
    return res.status(405).json({ erro: "Use GET." });
  }
  const disp = nomeDispositivo(req.query?.d);
  const agora = Math.floor(Date.now() / 1000);

  try {
    const [ult, media, faixa] = await Promise.all([
      db.execute({
        sql: "SELECT * FROM leituras WHERE dispositivo = ? ORDER BY ts DESC LIMIT 1",
        args: [disp],
      }),
      db.execute({
        sql: `SELECT AVG(pm25) AS pm25, AVG(pm10) AS pm10, COUNT(pm25) AS n
              FROM leituras WHERE dispositivo = ? AND ts >= ?`,
        args: [disp, agora - 3600],
      }),
      db.execute({
        sql: `SELECT MIN(COALESCE(bme_temp, dht_temp)) AS min, MAX(COALESCE(bme_temp, dht_temp)) AS max
              FROM leituras WHERE dispositivo = ? AND ts >= ?`,
        args: [disp, agora - 86400],
      }),
    ]);

    const u = ult.rows[0];
    if (!u) {
      return res.status(404).json({ erro: "Ainda não há leituras desta estação." });
    }

    const m = media.rows[0];
    const usaMedia = Number(m.n) >= 5;
    const ref = usaMedia
      ? { pm25: m.pm25, pm10: m.pm10 }
      : { pm25: u.pm25, pm10: u.pm10 };

    res.setHeader("Cache-Control", "public, s-maxage=15, stale-while-revalidate=30");
    return res.status(200).json({
      dispositivo: disp,
      ts: u.ts,
      idade_s: Math.max(0, agora - u.ts),
      temperatura: u.bme_temp ?? u.dht_temp,
      umidade: u.bme_umid ?? u.dht_umid,
      pressao: u.bme_pressao,
      temp_dht: u.dht_temp,
      umid_dht: u.dht_umid,
      pm1: u.pm1,
      pm25: u.pm25,
      pm10: u.pm10,
      gases: { ppm: u.mq_ppm, mv: u.mq_mv, limite: u.mq_do },
      wifi_rssi: u.rssi,
      media_1h: { pm25: m.pm25, pm10: m.pm10, amostras: Number(m.n) },
      iqa: iqa(ref),
      iqa_base: usaMedia ? "média da última hora" : "leitura atual",
      temp_24h: { min: faixa.rows[0].min, max: faixa.rows[0].max },
    });
  } catch (e) {
    console.error("Erro em /api/ultima:", e);
    return res.status(500).json({ erro: "Não foi possível consultar o banco." });
  }
}
