// Envia uma leitura ao ThingSpeak. A Write API Key fica só no servidor.
// Campos do canal:
//   1 Temperatura (BME280)   2 Umidade (BME280)   3 Pressão
//   4 PM2.5   5 PM10   6 Gases MQ135 (ppm est.)   7 Temperatura (DHT22)   8 Umidade (DHT22)
// O PM1.0 vai no campo "status" do ThingSpeak.
export async function enviarThingSpeak(d) {
  const chave = process.env.THINGSPEAK_WRITE_KEY;
  if (!chave) return { status: "desligado", id: null };

  const campos = {
    field1: d.bme_temp,
    field2: d.bme_umid,
    field3: d.bme_pressao,
    field4: d.pm25,
    field5: d.pm10,
    field6: d.mq_ppm,
    field7: d.dht_temp,
    field8: d.dht_umid,
  };
  const corpo = { api_key: chave };
  for (const [k, v] of Object.entries(campos)) if (v != null) corpo[k] = v;
  if (d.pm1 != null) corpo.status = `PM1.0=${d.pm1}`;

  const ctrl = new AbortController();
  const limite = setTimeout(() => ctrl.abort(), 6000);
  try {
    const r = await fetch("https://api.thingspeak.com/update.json", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(corpo),
      signal: ctrl.signal,
    });
    const j = await r.json().catch(() => null);
    // Sucesso devolve o registro com entry_id; falha devolve 0.
    const id = j && typeof j === "object" ? Number(j.entry_id) : Number(j);
    if (r.ok && Number.isFinite(id) && id > 0) return { status: "enviado", id };
    return { status: "falhou", id: null };
  } catch {
    return { status: "falhou", id: null };
  } finally {
    clearTimeout(limite);
  }
}
