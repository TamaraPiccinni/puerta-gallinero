// Copiá este archivo como "secrets.h" (en esta misma carpeta) y completalo.
// secrets.h NO se sube a GitHub (está en .gitignore).
#pragma once

// WiFi de casa
#define WIFI_SSID     "nombre_de_tu_wifi"
#define WIFI_PASS     "clave_del_wifi"

// Firebase (Configuración del proyecto > General)
#define FB_API_KEY    "AIzaSyCcAOzqwTHAHQsiOM-nFNft24IA-kmSoWU"
// Realtime Database, sin https:// ni barra final
#define FB_DB_HOST    "puerta-gallinero-49555-default-rtdb.firebaseio.com"
// Usuario del ESP32 (Authentication > Usuarios > Agregar usuario)
#define FB_EMAIL      "esp32@gallinero.local"
#define FB_PASSWORD   "una_clave_larga_solo_para_el_esp32"

// Cámara Foscam en la red de casa (la IP también se puede cambiar desde Ajustes en la app)
#define CAM_IP        "192.168.1.170"
#define CAM_PORT      88
#define CAM_USER      "admin"
#define CAM_PASS      "clave_de_la_camara"

// Avisos por WhatsApp con CallMeBot (ver docs/app.md). Dejar "" para no usarlos.
// Teléfono en formato internacional, por ejemplo +5493512345678
#define WA_TELEFONO   ""
#define WA_APIKEY     ""

// Avisos por Telegram (dejar vacío "" para no usarlos)
#define TG_TOKEN      ""
#define TG_CHAT_ID    ""

// Clave para actualizar el firmware por WiFi (la misma va en secrets.ini)
#define OTA_PASS      "otra_clave_para_actualizar"
