#!/usr/bin/env python3
"""
Servidor IoT TestExamen con mapa en tiempo real (OpenStreetMap + Leaflet).

Muestra lado a lado:
  - Panel izquierdo: datos cifrados (base64|hmac) que llegan del ESP32
  - Panel derecho: datos descifrados (counter|temp|lat|lng)
  - Mapa de fondo con la posicion en tiempo real

Dependencias: pip install pycryptodome flask
Uso: python3 server.py
"""

import base64
import hmac
import hashlib
import threading
from datetime import datetime
from flask import Flask, request, jsonify, Response

try:
    from Crypto.Cipher import AES
except ImportError:
    print("Instalar: pip install pycryptodome")
    exit(1)

AES_KEY = bytes([
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6,
    0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C
])
AES_IV = bytes([
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
])
HMAC_KEY = bytes([
    0x60, 0x3D, 0xEB, 0x10, 0x15, 0xCA, 0x71, 0xBE,
    0x2B, 0x73, 0xAE, 0xF0, 0x85, 0x7D, 0x77, 0x81,
    0x1F, 0x35, 0x2C, 0x07, 0x3B, 0x61, 0x08, 0xD7,
    0x2D, 0x98, 0x10, 0xA3, 0x09, 0x14, 0xDF, 0xF4
])

app = Flask(__name__)

data_lock = threading.Lock()
history = []
latest = None


def verify_and_decrypt(secure_data):
    parts = secure_data.strip().split('|')
    if len(parts) != 2:
        return False, {"error": "Formato invalido"}

    b64_ct, recv_hmac = parts[0], parts[1]

    computed = hmac.new(HMAC_KEY, b64_ct.encode(), hashlib.sha256).hexdigest()
    if not hmac.compare_digest(computed, recv_hmac):
        return False, {"error": "HMAC no coincide"}

    try:
        ct = base64.b64decode(b64_ct)
    except Exception:
        return False, {"error": "Base64 invalido"}

    cipher = AES.new(AES_KEY, AES.MODE_CBC, AES_IV)
    pt = cipher.decrypt(ct)
    pad = pt[-1]
    if pad < 1 or pad > 16:
        return False, {"error": "Padding invalido"}
    plaintext = pt[:-pad].decode('utf-8')

    fields = plaintext.split('|')
    if len(fields) != 5:
        return False, {"error": f"Campos inesperados: {plaintext}"}

    return True, {
        "counter": int(fields[0]),
        "temperature": float(fields[1]),
        "latitude": float(fields[2]),
        "longitude": float(fields[3]),
        "altitude": float(fields[4]),
        "timestamp": datetime.now().strftime("%H:%M:%S"),
        "raw_encrypted": secure_data.strip(),
    }


@app.route('/api/data', methods=['POST'])
def receive_data():
    global latest
    secure = request.get_data(as_text=True)
    ok, result = verify_and_decrypt(secure)

    if ok:
        with data_lock:
            latest = result
            history.append(dict(result))
            if len(history) > 100:
                history.pop(0)
        print(f"[{result['timestamp']}] #{result['counter']} "
              f"temp={result['temperature']}C "
              f"lat={result['latitude']} lng={result['longitude']}")
        return jsonify({"status": "ok"}), 200
    else:
        print(f"ERROR: {result['error']}")
        return jsonify({"status": "error", "message": result["error"]}), 400


@app.route('/api/latest', methods=['GET'])
def get_latest():
    with data_lock:
        return jsonify({
            "latest": latest,
            "history": history[-3:],
            "count": len(history),
        })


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

  .panel h1 {
    font-size: 14px; margin-bottom: 4px;
    display: flex; align-items: center; gap: 8px;
  }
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
  #last-update .dot { display: inline-block; width: 8px; height: 8px; border-radius: 50%; margin-right: 6px; vertical-align: middle; }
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

<div class="panel" id="panel-left">
  <h1>lock Datos Cifrados</h1>
  <div class="sub">Lo que llega del ESP32 (AES-128-CBC + HMAC)</div>
  <div id="cipher-list"><div class="entry" style="text-align:center;color:#7a8a99">Esperando...</div></div>
</div>

<div class="panel" id="panel-right">
  <h1>IoT TestExamen</h1>
  <div class="sub">Datos descifrados en tiempo real</div>
  <div class="stat"><span>Counter</span><span class="val" id="d-counter">--</span></div>
  <div class="stat"><span>Temp</span><span class="val temp" id="d-temp">--</span></div>
  <div class="stat"><span>Latitud</span><span class="val gps" id="d-lat">--</span></div>
  <div class="stat"><span>Longitud</span><span class="val gps" id="d-lng">--</span></div>
  <div class="stat"><span>Altitud</span><span class="val gps" id="d-alt">--</span></div>
  <div class="stat"><span>Hora</span><span class="val cyan" id="d-time">--</span></div>
  <div class="stat"><span>Total</span><span class="val cyan" id="d-total">0</span></div>
  <div id="last-update"><span class="dot off" id="dot" style="display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:6px;vertical-align:middle"></span><span id="status-text">Esperando...</span></div>
</div>

<script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js"></script>
<script>
const map = L.map('map').setView([6.2442, -75.5812], 16);
L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', {
  attribution: '&copy; OpenStreetMap', maxZoom: 19
}).addTo(map);

let marker = null;
let path = [];

function esc(s) { return String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;'); }

function renderCipher(items) {
  const el = document.getElementById('cipher-list');
  if (!items.length) { el.innerHTML = '<div class="entry" style="text-align:center;color:#7a8a99">Esperando...</div>'; return; }
  el.innerHTML = items.map(h => {
    const parts = h.raw_encrypted.split('|');
    const ct = parts[0] || '';
    const hm = parts[1] || '';
    return '<div class="entry">'
      + '<div class="hdr">#' + h.counter + ' <span class="ts">' + h.timestamp + '</span></div>'
      + '<div class="cipher">'
      + '<span class="ct">' + esc(ct) + '</span>'
      + '<span class="sep"> | </span>'
      + '<span class="hm">' + esc(hm) + '</span>'
      + '</div></div>';
  }).join('');
}

function renderPlain(items) {
  if (!items.length) return;
  const h = items[items.length - 1];
  document.getElementById('d-counter').textContent = h.counter;
  document.getElementById('d-temp').textContent = h.temperature + ' C';
  document.getElementById('d-lat').textContent = h.latitude.toFixed(6);
  document.getElementById('d-lng').textContent = h.longitude.toFixed(6);
  document.getElementById('d-alt').textContent = h.altitude.toFixed(1) + ' m';
  document.getElementById('d-time').textContent = h.timestamp;
}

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
        .bindPopup('#' + d.latest.counter + '<br>Temp: ' + d.latest.temperature + ' C<br>Alt: ' + d.latest.altitude.toFixed(1) + ' m')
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


@app.route('/')
def index():
    return Response(HTML_PAGE, content_type='text/html; charset=utf-8')


if __name__ == '__main__':
    print("=" * 55)
    print("  IoT TestExamen - Servidor")
    print("  Mapa:    http://0.0.0.0:5000")
    print("  API:     POST http://0.0.0.0:5000/api/data")
    print("  Ultimo:  GET  http://0.0.0.0:5000/api/latest")
    print("=" * 55)
    app.run(host='0.0.0.0', port=5000, threaded=True)
