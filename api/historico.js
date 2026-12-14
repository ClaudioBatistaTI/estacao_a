// GET /api/historico?horas=24&d=estacao-01  -> médias em até 144 intervalos
import { db } from "../lib/db.js";
import { nomeDispositivo } from "../lib/util.js";

export default async function handler(req, res) {
  if (req.method !== "GET") {
    res.setHeader("Allow", "GET");
    return res.status(405).json({ erro: "Use GET." });
  }
  const disp = nomeDispositivo(req.query?.d);
  const horas = Math.min(168, Math.max(1, Math.floor(Number(req.query?.horas)) || 24));
  const ate = Math.floor(Date.now() / 1000);
  const de = ate - horas * 3600;
  const passo = Math.max(60, Math.round((horas * 3600) / 144));

  try {
    const r = await db.execute({
      sql: `SELECT (ts / CAST(? AS INTEGER)) * CAST(? AS INTEGER) AS t,
                   AVG(COALESCE(bme_temp, dht_temp)) AS temp,
                   AVG(COALESCE(bme_umid, dht_umid)) AS umid,
                   AVG(bme_pressao) AS pressao,
                   AVG(pm25) AS pm25,
                   AVG(pm10) AS pm10,
                   AVG(mq_ppm) AS mq
            FROM leituras
            WHERE dispositivo = ? AND ts >= ?
            GROUP BY t
            ORDER BY t`,
      args: [passo, passo, disp, de],
    });
    res.setHeader("Cache-Control", "public, s-maxage=60, stale-while-revalidate=120");
    return res.status(200).json({ de, ate, passo, pontos: r.rows });
  } catch (e) {
    console.error("Erro em /api/historico:", e);
    return res.status(500).json({ erro: "Não foi possível consultar o banco." });
  }
}
