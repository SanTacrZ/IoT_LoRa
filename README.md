# IoT_LoRa

Sistema IoT con **ESP32 TTGO T-Beam** que captura temperatura y GPS, protege los datos con **AES-128-CBC + HMAC-SHA256**, y los envía por HTTP a un servidor Flask para visualización en tiempo real sobre mapa.

## Tabla de contenido

- [Resumen](#resumen)
- [Arquitectura](#arquitectura)
- [Tecnologías](#tecnologías)
- [Estructura del proyecto](#estructura-del-proyecto)
- [Flujo de datos](#flujo-de-datos)
- [Requisitos](#requisitos)
- [Instalación y ejecución](#instalación-y-ejecución)
- [Pruebas](#pruebas)
- [API del servidor](#api-del-servidor)
- [Seguridad y buenas prácticas](#seguridad-y-buenas-prácticas)
- [Solución de problemas](#solución-de-problemas)

## Resumen

El firmware implementa una máquina de estados que:
1. Inicia periféricos de la placa.
2. Se conecta a WiFi.
3. Lee sensores (temperatura + GPS).
4. Empaqueta y cifra el payload.
5. Publica los datos al servidor.
6. Muestra estado en OLED.
7. Entra en deep sleep para ahorrar energía.

El servidor:
- Verifica HMAC.
- Descifra y parsea los datos.
- Expone API REST.
- Muestra panel en vivo con historial y mapa (Leaflet/OpenStreetMap).

## Arquitectura

### Firmware (`src/`)
- `main.cpp`: lógica principal y máquina de estados.
- `config.h`: parámetros de red, URL de servidor y claves criptográficas.
- `crypto.h`: cifrado AES-CBC, padding PKCS#7, HMAC-SHA256 y utilidades Base64.
- `LoRaBoards.*` + `utilities.h`: inicialización de hardware (pantalla, GPS, energía, etc.).

### Servidor (`server/`)
- `server.py`: API Flask + verificación/descifrado + dashboard web en tiempo real.

### Pruebas (`test/`)
- `test_payload.cpp`: pruebas unitarias de formato de payload y funciones criptográficas.

## Tecnologías

- **Firmware**: PlatformIO + Arduino framework (ESP32).
- **Librerías embebidas**:
  - LoRa
  - XPowersLib
  - U8g2
  - TinyGPSPlus
  - ClosedCube HDC1080
- **Servidor**: Python 3 + Flask + PyCryptodome.
- **Visualización**: Leaflet + OpenStreetMap.

## Estructura del proyecto

```text
IoT_LoRa/
├── platformio.ini
├── src/
│   ├── main.cpp
│   ├── config.h
│   ├── crypto.h
│   ├── LoRaBoards.cpp
│   ├── LoRaBoards.h
│   └── utilities.h
├── server/
│   └── server.py
├── test/
│   └── test_payload.cpp
└── README.md
```

## Flujo de datos

1. Se genera payload plano:
   - `counter|temperature|latitude|longitude|altitude`
2. Se aplica padding PKCS#7.
3. Se cifra con AES-128-CBC.
4. El cifrado se codifica en Base64.
5. Se calcula HMAC-SHA256 sobre el Base64.
6. Se envía como:
   - `base64(ciphertext)|hmac_hex`
7. El servidor valida HMAC, descifra y publica resultado.

## Requisitos

### Hardware
- TTGO T-Beam (ESP32)
- Sensor HDC1080 (temperatura/humedad)
- Módulo GPS (integrado según variante de placa)
- Pantalla OLED compatible (si aplica en la variante usada)

### Software
- [PlatformIO](https://platformio.org/)
- Python 3.9+ (recomendado)
- `pip` para dependencias del servidor

## Instalación y ejecución

### 1) Firmware (ESP32)

### Configurar parámetros
Editar:
- `/home/runner/work/IoT_LoRa/IoT_LoRa/src/config.h`

Ajustar:
- `WIFI_SSID`
- `WIFI_PASSWORD`
- `SERVER_URL`
- `AES_KEY`, `AES_IV`, `HMAC_KEY` (deben coincidir con servidor)

### Compilar
```bash
pio run
```

### Cargar al dispositivo
```bash
pio run -t upload
```

### Monitor serial
```bash
pio device monitor -b 115200
```

### 2) Servidor

Ir al directorio del servidor:
```bash
cd /home/runner/work/IoT_LoRa/IoT_LoRa/server
```

Instalar dependencias:
```bash
pip install flask pycryptodome
```

Ejecutar:
```bash
python3 server.py
```

Accesos:
- Dashboard: `http://0.0.0.0:5000/`
- API recepción: `POST /api/data`
- API último dato: `GET /api/latest`

## Pruebas

Desde la raíz del proyecto:
```bash
pio test -e ttgo-t-beam
```

Las pruebas validan:
- Formato del payload.
- Integridad de cifrado/descifrado.
- Detección de manipulación HMAC.

## API del servidor

### `POST /api/data`
Recibe texto plano con formato:
```text
base64(ciphertext)|hmac_hex
```

Respuesta:
- `200`: `{"status":"ok"}`
- `400`: `{"status":"error","message":"..."}`

### `GET /api/latest`
Devuelve:
- `latest`: último registro válido
- `history`: últimos 3 registros
- `count`: total de registros almacenados en memoria

## Seguridad y buenas prácticas

- No usar claves estáticas en producción.
- Rotar claves periódicamente.
- Usar HTTPS/TLS en lugar de HTTP cuando sea posible.
- Mantener SSID/contraseñas y claves fuera del código fuente en entornos reales.
- Asegurar que firmware y servidor usen exactamente el mismo esquema criptográfico.

## Solución de problemas

- **No conecta a WiFi**: verificar SSID, contraseña y cobertura.
- **HTTP POST failed**: validar IP/puerto del servidor y conectividad en la red local.
- **HMAC no coincide**: comprobar que `HMAC_KEY` sea idéntica en firmware y servidor.
- **Padding inválido / Base64 inválido**: revisar transmisión y consistencia de claves/IV.
- **GPS inválido**: esperar fix de satélites y confirmar pines/variante de placa.
