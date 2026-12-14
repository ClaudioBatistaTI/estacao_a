// Índice de qualidade do ar (AQI) da EPA dos EUA, com os limites de PM2.5 revisados em maio de 2024.
// Os limites oficiais são para médias de 24 h; aqui o painel usa a média da última hora,
// então o valor é uma indicação, não um índice oficial.
// Colunas: [conc. mínima, conc. máxima, índice mínimo, índice máximo]
const PM25 = [
  [0.0, 9.0, 0, 50],
  [9.1, 35.4, 51, 100],
  [35.5, 55.4, 101, 150],
  [55.5, 125.4, 151, 200],
  [125.5, 225.4, 201, 300],
  [225.5, 325.4, 301, 500],
];
const PM10 = [
  [0, 54, 0, 50],
  [55, 154, 51, 100],
  [155, 254, 101, 150],
  [255, 354, 151, 200],
  [355, 424, 201, 300],
  [425, 504, 301, 400],
  [505, 604, 401, 500],
];

const CATEGORIAS = [
  "Boa",
  "Moderada",
  "Ruim para grupos sensíveis",
  "Ruim",
  "Muito ruim",
  "Perigosa",
];

function calcular(c, tabela) {
  if (!Number.isFinite(c) || c < 0) return null;
  for (const [cLo, cHi, iLo, iHi] of tabela) {
    if (c <= cHi) {
      return Math.round(((iHi - iLo) / (cHi - cLo)) * (Math.max(c, cLo) - cLo) + iLo);
    }
  }
  return 500;
}

function nivel(valor) {
  if (valor <= 50) return 0;
  if (valor <= 100) return 1;
  if (valor <= 150) return 2;
  if (valor <= 200) return 3;
  if (valor <= 300) return 4;
  return 5;
}

export function iqa({ pm25, pm10 }) {
  const a = pm25 == null ? null : calcular(Math.floor(pm25 * 10) / 10, PM25);
  const b = pm10 == null ? null : calcular(Math.floor(pm10), PM10);
  if (a == null && b == null) return null;
  const usaPm25 = b == null || (a != null && a >= b);
  const valor = usaPm25 ? a : b;
  const n = nivel(valor);
  return { valor, nivel: n, categoria: CATEGORIAS[n], poluente: usaPm25 ? "PM2.5" : "PM10" };
}
