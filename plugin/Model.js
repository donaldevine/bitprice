.pragma library

function positive(value) {
  var n = typeof value === "number" || typeof value === "string" ? Number(value) : NaN
  return isFinite(n) && n > 0 ? n : 0
}

function json(raw) {
  try { return JSON.parse(raw) || {} } catch (e) { return {} }
}

// Each returns 0 when the response holds no usable number.
function btcPrice(raw) { return positive((json(raw).data || {}).amount) }
function xbtUsd(raw) { return positive(json(raw).price) }
function usdRate(raw, currency) { return positive(((json(raw).data || {}).rates || {})[currency]) }

function currencyCode(value, fallback) {
  var code = String(value || "").trim().toUpperCase()
  return /^[A-Z]{3}$/.test(code) ? code : fallback
}

function decimals(currency, price) {
  return currency === "JPY" || currency === "KRW" || price >= 1000 ? 0 : 2
}
