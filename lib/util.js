// Nome de dispositivo seguro (letras, números, "-" e "_"); cai no padrão se inválido.
export function nomeDispositivo(valor) {
  const v = typeof valor === "string" ? valor : "";
  return /^[A-Za-z0-9_-]{1,40}$/.test(v)
    ? v
    : process.env.DISPOSITIVO_PADRAO || "estacao-01";
}
