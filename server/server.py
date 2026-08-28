#!/usr/bin/env python3
"""
@file    server.py
@brief   Servidor Flask para recepcion, descifrado y visualizacion de datos IoT.
@details Recibe payloads cifrados del colector LoRa / ESP32 via HTTP POST,
         verifica la integridad (HMAC-SHA256), descifra los datos
         (AES-128-CBC) y los visualiza en un dashboard web con mapa.

         Endpoints:
           - GET  /             -> Dashboard web (HTML + JS + mapa)
           - POST /api/data     -> Recibe payload cifrado (formato id|temp|lat|lon cifrado)
           - POST /data         -> Alias del endpoint anterior (usado por el colector)
           - GET  /api/latest   -> Devuelve ultimo dato + historial reciente

         Dependencias:
           pip install flask pycryptodome

         Uso:
           python3 server.py
           Abrir http://localhost:5000 en un navegador
"""

# ================================================================
#  IMPORTACIONES
# ================================================================
import base64          # Codificacion/decodificacion Base64 (para ciphertext)
import hmac            # Calculo de HMAC (Hash-based Message Authentication Code)
import hashlib         # Algoritmos de hash: SHA-256 para HMAC
import threading       # Primitivas de concurrencia: Lock para datos compartidos
from datetime import datetime  # Timestamps para registros

from flask import Flask, request, jsonify, Response  # Framework web Flask

try:
    from Crypto.Cipher import AES  # Cipher AES para descifrado CBC
except ImportError:
    print("Instalar: pip install pycryptodome")
    exit(1)

# ================================================================
#  CLAVES CRIPTOGRAFICAS (DEBEN COINCIDIR CON src/config.h DEL ESP32)
# ================================================================

# Clave AES-128 (16 bytes) para descifrado CBC
AES_KEY = bytes([
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6,  # Bytes 0-7
    0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C   # Bytes 8-15
])

# Vector de inicializacion AES-CBC (16 bytes)
AES_IV = bytes([
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,  # Bytes 0-7
    0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F   # Bytes 8-15
])

# Clave HMAC-SHA256 (32 bytes) para verificacion de integridad
HMAC_KEY = bytes([
    0x60, 0x3D, 0xEB, 0x10, 0x15, 0xCA, 0x71, 0xBE,  # Bytes 0-7
    0x2B, 0x73, 0xAE, 0xF0, 0x85, 0x7D, 0x77, 0x81,  # Bytes 8-15
    0x1F, 0x35, 0x2C, 0x07, 0x3B, 0x61, 0x08, 0xD7,  # Bytes 16-23
    0x2D, 0x98, 0x10, 0xA3, 0x09, 0x14, 0xDF, 0xF4   # Bytes 24-31
])

# ================================================================
#  INICIALIZACION DE FLASK
# ================================================================
app = Flask(__name__)

# ================================================================
#  ESTADO COMPARTIDO DEL SERVIDOR
# ================================================================
data_lock = threading.Lock()   # Lock para acceso seguro a datos compartidos

# Historial de los ultimos 100 paquetes recibidos
history = []

# Ultimo paquete recibido exitosamente
latest = None


def verify_and_decrypt(secure_data):
    """
    @brief   Verifica la integridad (HMAC) y descifra (AES) un paquete recibido.
    @param   secure_data  String en formato "base64(ciphertext)|hmac_hex"
    @return  Tupla (bool, dict): (True, datos_descifrados) o (False, error_info)

    @details Flujo completo:
              1. Separar el string en Base64 y HMAC usando '|' como delimitador.
              2. Validar que existan exactamente 2 partes.
              3. Recalcular HMAC-SHA256 sobre la porcion Base64.
              4. Comparar HMAC recibido con el recalculado.
              5. Decodificar Base64 a bytes (ciphertext).
              6. Descifrar AES-128-CBC usando la clave y IV compartidos.
              7. Eliminar padding PKCS7 del plaintext resultante.
              8. Parsear el payload "id|temp|lat|lon" a diccionario.
    """
    # --- PASO 1: Separar Base64 y HMAC ---
    parts = secure_data.strip().split('|')
    if len(parts) != 2:
        return False, {"error": "Formato invalido"}

    b64_ct, recv_hmac = parts[0], parts[1]

    # --- PASO 2: Verificar HMAC-SHA256 sobre la porcion Base64 ---
    computed = hmac.new(HMAC_KEY, b64_ct.encode(), hashlib.sha256).hexdigest()

    # Comparacion constante en tiempo (evita timing attacks)
    if not hmac.compare_digest(computed, recv_hmac):
        return False, {"error": "HMAC no coincide"}

    # --- PASO 3: Decodificar Base64 ---
    try:
        ct = base64.b64decode(b64_ct)
    except Exception:
        return False, {"error": "Base64 invalido"}

    # --- PASO 4: Descifrar AES-128-CBC ---
    cipher = AES.new(AES_KEY, AES.MODE_CBC, AES_IV)
    pt = cipher.decrypt(ct)

    # --- PASO 5: Eliminar padding PKCS7 ---
    pad = pt[-1]
    if pad < 1 or pad > 16:
        return False, {"error": "Padding invalido"}
    try:
        plaintext = pt[:-pad].decode('utf-8')
    except UnicodeDecodeError:
        return False, {"error": "UTF-8 invalido tras descifrar"}

    # --- PASO 6: Parsear payload a diccionario ---
    # Formato enviado por el ESP32: "DEVICE_ID|temp|lat|lon"
    fields = plaintext.split('|')
    if len(fields) != 4:
        return False, {"error": "Campos inesperados: " + plaintext}

    try:
        result = {
            "device_id": fields[0],               # ID del participante (string)
            "temperature": float(fields[1]),      # Temperatura en grados Celsius
            "latitude": float(fields[2]),         # Latitud GPS en grados decimales
            "longitude": float(fields[3]),        # Longitud GPS en grados decimales
            "timestamp": datetime.now().strftime("%H:%M:%S"),  # Hora local del servidor
            "raw_encrypted": secure_data.strip(), # String cifrado original
        }
    except ValueError:
        return False, {"error": "Valores numericos invalidos: " + plaintext}

    return True, result


# ================================================================
#  ENDPOINT: POST /api/data  (alias: POST /data)
#  Recibe payloads cifrados del ESP32/colector.
# ================================================================
@app.route('/api/data', methods=['POST'])
@app.route('/data', methods=['POST'])
def receive_data():
    """
    @brief   Endpoint receptor de datos cifrados.
    @details Lee el body del POST como texto plano, lo verifica con
             verify_and_decrypt(), almacena el resultado en el historial.
    @return  Response JSON con status "ok" (200) o "error" (400).
    """
    global latest

    secure = request.get_data(as_text=True)

    ok, result = verify_and_decrypt(secure)

    if ok:
        with data_lock:
            latest = result
            history.append(dict(result))

            if len(history) > 100:
                history.pop(0)  # Mantener solo los ultimos 100 registros

        # Imprimir resumen en consola del servidor
        print("[" + result['timestamp'] + "] "
              + result['device_id']
              + " temp=" + str(result['temperature']) + "C"
              + " lat=" + str(result['latitude'])
              + " lng=" + str(result['longitude']))

        return jsonify({"status": "ok"}), 200
    else:
        print("ERROR: " + result.get('error', 'desconocido'))
        return jsonify({"status": "error", "message": result.get("error", "error")}), 400


# ================================================================
#  ENDPOINT: GET /api/latest
#  Devuelve el ultimo dato recibido y los ultimos 3 registros.
# ================================================================
@app.route('/api/latest', methods=['GET'])
def get_latest():
    """
    @brief   Endpoint consultivo para obtener el estado actual del servidor.
    @return  Response JSON con latest, history y count.
    """
    with data_lock:
        return jsonify({
            "latest": latest,
            "history": history[-3:],
            "count": len(history),
        })


# ================================================================
#  DASHBOARD WEB (HTML EMBEBIDO)
#  - Mapa OpenStreetMap via Leaflet.js
#  - Panel izquierdo: datos cifrados crudos
#  - Panel derecho: datos descifrados formateados
#  - Polling automatico cada 3 segundos
# ================================================================
HTML_PAGE = """<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>IoT TestExamen - Cifrado vs Descifrado</title>
<link rel="stylesheet" href="https://unpkg.com/leaflet@1.9.4/dist/leaflet.css"/>
<style>
  * { margin: 0; padding: 0; box-sizing: border-box; }
  body, html { height: 100%; font-family: 'Segoe UI', sans-serif; overflow: hidden; }

  #map { position: absolute; top: 0; left: 0; width: 100%; height: 100%; z-index: 1; }

  .panel {
    position: absolute; top: 12px; z-index: 1000;
    background: rgba(15,22,30,0.94); color: #e0e6ed;
    border-radius: 12px; padding: 16px;
    box-shadow: 0 4px 24px rgba(0,0,0,0.5);
    backdrop-filter: blur(8px);
    width: 340px; max-height: 92vh; overflow-y: auto;
  }
  #panel-left { left: 12px; }
  #panel-right { right: 12px; }

  .panel h1 { font-size: 14px; margin-bottom: 4px; display: flex; align-items: center; gap: 8px; }
  .panel .sub { font-size: 11px; color: #7a8a99; margin-bottom: 12px; }

  .entry {
    background: rgba(255,255,255,0.04);
    border: 1px solid rgba(255,255,255,0.08);
    border-radius: 8px; padding: 10px 12px; margin-bottom: 8px;
  }
  .entry .hdr {
    font-size: 12px; color: #4fc3f7; font-weight: bold;
    display: flex; justify-content: space-between; margin-bottom: 6px;
  }
  .entry .ts { color: #7a8a99; font-weight: normal; }

  .cipher { font-family: 'Courier New', monospace; font-size: 11px; word-break: break-all; }
  .cipher .ct { color: #ff9800; }
  .cipher .hm { color: #ab47bc; }
  .cipher .sep { color: #555; }

  .plain { font-family: 'Courier New', monospace; font-size: 12px; }
  .plain .lbl { color: #7a8a99; }
  .plain .v { color: #66bb6a; }
  .plain .v.t { color: #ff7043; }
  .plain .v.g { color: #42a5f5; }

  .stat { display: flex; justify-content: space-between; margin: 6px 0; font-size: 14px; }
  .stat .val { font-weight: bold; color: #66bb6a; }
  .stat .val.temp { color: #ff7043; }
  .stat .val.gps { color: #42a5f5; }
  .stat .val.cyan { color: #4fc3f7; }

  #last-update { margin-top: 10px; font-size: 12px; text-align: center; }
  #last-update .dot {
    display: inline-block; width: 8px; height: 8px; border-radius: 50%;
    margin-right: 6px; vertical-align: middle;
  }
  #last-update .dot.on { background: #4caf50; animation: pulse 2s infinite; }
  #last-update .dot.off { background: #f44336; }

  #statusbar {
    position: absolute; bottom: 12px; left: 50%; transform: translateX(-50%);
    z-index: 1000; background: rgba(15,22,30,0.94);
    border-radius: 20px; padding: 8px 20px;
    display: flex; align-items: center; gap: 10px;
    box-shadow: 0 4px 16px rgba(0,0,0,0.4);
  }
  .dot { width: 8px; height: 8px; border-radius: 50%; }
  .dot.on { background: #4caf50; animation: pulse 2s infinite; }
  .dot.off { background: #f44336; }
  @keyframes pulse { 0%,100%{opacity:1} 50%{opacity:0.3} }
  #statusbar span { font-size: 12px; color: #e0e6ed; }
  #statusbar .total { color: #4fc3f7; font-weight: bold; }
</style>
</head>
<body>
<div id="map"></div>

<!-- Panel izquierdo: payloads CIFRADOS que llegan del ESP32 -->
<div class="panel" id="panel-left">
  <h1>&#128274; Datos Cifrados</h1>
  <div class="sub">Lo que llega del ESP32 (AES-128-CBC + HMAC)</div>
  <div id="cipher-list">
    <div class="entry" style="text-align:center;color:#7a8a99">Esperando...</div>
  </div>
</div>

<!-- Panel derecho: datos DESCIFRADOS en tiempo real -->
<div class="panel" id="panel-right">
  <h1>IoT TestExamen</h1>
  <div class="sub">Datos descifrados en tiempo real</div>
  <div class="stat"><span>ID</span><span class="val cyan" id="d-id">--</span></div>
  <div class="stat"><span>Temp</span><span class="val temp" id="d-temp">--</span></div>
  <div class="stat"><span>Latitud</span><span class="val gps" id="d-lat">--</span></div>
  <div class="stat"><span>Longitud</span><span class="val gps" id="d-lng">--</span></div>
  <div class="stat"><span>Hora</span><span class="val cyan" id="d-time">--</span></div>
  <div class="stat"><span>Total</span><span class="val cyan" id="d-total">0</span></div>
  <div id="last-update">
    <span class="dot off" id="dot"></span>
    <span id="status-text">Esperando...</span>
  </div>
</div>

<script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js"></script>
<script>
// Mapa: centro inicial UPB Medellin
const map = L.map('map').setView([6.245259, -75.596510], 16);
L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', {
  attribution: '&copy; OpenStreetMap',
  maxZoom: 19
}).addTo(map);

let marker = null;
let path = [];

// Escapa caracteres HTML para prevenir XSS
function esc(s) { return String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;'); }

// Renderiza la lista de datos cifrados en el panel izquierdo
function renderCipher(items) {
  const el = document.getElementById('cipher-list');
  if (!items.length) {
    el.innerHTML = '<div class="entry" style="text-align:center;color:#7a8a99">Esperando...</div>';
    return;
  }
  el.innerHTML = items.map(h => {
    const parts = h.raw_encrypted.split('|');
    const ct = parts[0] || '';
    const hm = parts[1] || '';
    return '<div class="entry">'
      + '<div class="hdr">#' + esc(h.device_id) + ' <span class="ts">' + h.timestamp + '</span></div>'
      + '<div class="cipher">'
      + '<span class="ct">' + esc(ct) + '</span>'
      + '<span class="sep"> | </span>'
      + '<span class="hm">' + esc(hm) + '</span>'
      + '</div></div>';
  }).join('');
}

// Renderiza los datos descifrados en el panel derecho
function renderPlain(items) {
  if (!items.length) return;
  const h = items[items.length - 1];
  document.getElementById('d-id').textContent = h.device_id;
  document.getElementById('d-temp').textContent = h.temperature.toFixed(2) + ' C';
  document.getElementById('d-lat').textContent = h.latitude.toFixed(6);
  document.getElementById('d-lng').textContent = h.longitude.toFixed(6);
  document.getElementById('d-time').textContent = h.timestamp;
}

// Polling cada 3 segundos
async function poll() {
  try {
    const r = await fetch('/api/latest');
    const d = await r.json();
    const dot = document.getElementById('dot');
    const st = document.getElementById('status-text');

    if (d.latest) {
      dot.className = 'dot on';
      st.textContent = 'En vivo';
      document.getElementById('d-total').textContent = d.count;

      renderCipher(d.history);
      renderPlain(d.history);

      const lat = d.latest.latitude;
      const lng = d.latest.longitude;

      if (marker) map.removeLayer(marker);
      marker = L.marker([lat, lng]).addTo(map)
        .bindPopup('#' + esc(d.latest.device_id)
          + '<br>Temp: ' + d.latest.temperature.toFixed(2) + ' C')
        .openPopup();

      path.push([lat, lng]);
      if (window.trackLine) map.removeLayer(window.trackLine);
      window.trackLine = L.polyline(path, {color:'#4fc3f7', weight:3}).addTo(map);
      map.panTo([lat, lng]);
    }
  } catch(e) {
    document.getElementById('dot').className = 'dot off';
    document.getElementById('status-text').textContent = 'Sin conexion';
  }
}

poll();
setInterval(poll, 3000);
</script>
</body>
</html>"""


# ================================================================
#  ENDPOINT: GET /
#  Sirve el dashboard web completo.
# ================================================================
@app.route('/')
def index():
    return Response(HTML_PAGE, content_type='text/html; charset=utf-8')


# ================================================================
#  PUNTO DE ENTRADA PRINCIPAL
# ================================================================
if __name__ == '__main__':
    print("=" * 55)
    print("  IoT TestExamen - Servidor")
    print("  Mapa:    http://0.0.0.0/data")
    print("  API:     POST http://0.0.0.0/data  (alias /api/data)")
    print("  Ultimo:  GET  http://0.0.0.0/api/latest")
    print("=" * 55)

    # host='0.0.0.0': escuchar en todas las interfaces
    app.run(host='0.0.0.0', port=80, threaded=True)
