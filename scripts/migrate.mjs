// Cria as tabelas no Turso. Uso: npm run migrate  (lê .env.local)
import { readFile } from "node:fs/promises";
import { db } from "../lib/db.js";

const sql = await readFile(new URL("../db/schema.sql", import.meta.url), "utf8");
await db.executeMultiple(sql);
const r = await db.execute("SELECT COUNT(*) AS total FROM leituras");
console.log(`Banco pronto. Leituras gravadas: ${r.rows[0].total}`);
