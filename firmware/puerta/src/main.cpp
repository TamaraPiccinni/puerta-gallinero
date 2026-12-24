// Puerta automática del gallinero - firmware completo (ESP32)
//
// - Abre al amanecer y cierra después del atardecer (Los Aromos, Córdoba).
// - Comandos y estado por Firebase Realtime Database (app del celular).
// - Láser VL53L0X para saber la posición de la hoja y detectar trabas.
// - Si algo frena la puerta al cerrar, vuelve a abrir y reintenta (3 veces).
// - Sensores de agua (bidón y bebedero), voltaje de batería y foto de la Foscam.
// - Avisos por Telegram.
//
// Los horarios funcionan aunque se corte internet: el reloj se sincroniza
// por NTP al arrancar y después sigue solo.

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <VL53L0X.h>
#include <ArduinoJson.h>
#include <time.h>
#include <math.h>
#include "mbedtls/base64.h"
#include <Preferences.h>
#include <ArduinoOTA.h>
#include <ThreeWire.h>
#include <RtcDS1302.h>
#include <sys/time.h>
#include "esp_sntp.h"
#include "secrets.h"
#ifndef OTA_PASS
#error "Falta OTA_PASS en secrets.h (ver secrets.example.h)"
#endif

#define VERSION "1.0.0"

// ---------- Pines ----------
const int PIN_ENA = 25, PIN_IN1 = 26, PIN_IN2 = 27;  // L298N
const int PIN_XSHUT = 4;                              // VL53L0X (SDA 21, SCL 22)
const int PIN_BIDON = 35;      // XKC-Y25 (salida por divisor 27k/10k)
const int PIN_BEB_OUT = 32;    // tornillo 1 del bebedero
const int PIN_BEB_IN = 33;     // tornillo 2 (con 100k a GND)
const int PIN_BAT = 34;        // batería por divisor 100k/100k
const int PIN_BOTON = 13;      // pulsador manual entre el pin y GND

// ---------- Lugar ----------
const float LATITUD = -31.74, LONGITUD = -64.44, ZONA_HORARIA = -3;

// ---------- Movimiento ----------
const uint32_t TIEMPO_MAX_MS = 240000; // corte de seguridad (alcanza para engranajes con reducción)
const uint32_t GRACIA_MS = 6000;       // al arrancar, el carro tiene 25 mm de juego
const uint32_t QUIETO_MS = 3000;       // sin avance = frenada
const int PWM_ARRANQUE = 140;          // arranca con fuerza para vencer el rozamiento
const int TOL_MM = 10;  // margen para considerar que apoyó en el umbral
const int MAX_REINTENTOS = 3;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  #define PWM_INICIAR()   ledcAttach(PIN_ENA, 1000, 8)
  #define PWM_ESCRIBIR(v) ledcWrite(PIN_ENA, (v))
#else
  #define PWM_INICIAR()   do { ledcSetup(0, 1000, 8); ledcAttachPin(PIN_ENA, 0); } while (0)
  #define PWM_ESCRIBIR(v) ledcWrite(0, (v))
#endif

// ---------- Configuración (se edita desde la app) ----------
struct Config {
  bool automatico = true;
  int margenAbrir = 0;     // minutos después del amanecer
  int margenCerrar = 30;   // minutos después de la puesta del sol
  int mmAbierta = 80;      // distancia del láser con la puerta arriba
  int mmCerrada = 400;     // distancia del láser con la puerta abajo
  bool invertir = false;   // si el motor gira al revés
  bool usarBidon = false;
  bool usarBebedero = false;
  int umbralBebedero = 400;
  String camIp = CAM_IP;   // el router de Starlink no permite reservar IP
  bool horarioFijo = false; // false = según el sol; true = horas fijas
  int fijoAbrir = 6 * 60;   // minutos desde medianoche
  int fijoCerrar = 20 * 60;
  int segundosCerrar = 6;   // sin avanzar al cerrar antes de considerar que algo la frenó
  bool detectarObstaculo = false;  // si está apagado, baja de una hasta la medida de cerrada
  bool cerrarPorTiempo = true;     // baja durante el tiempo que tardó en subir (más preciso que el láser abajo)
  int segundosBajada = 0;          // 0 = automático (tiempo de la última apertura completa)
  bool usarLaser = false;          // false = todo por tiempo (el láser lee mal con sol)
  float segundosAbrir = 0;         // tiempo de subida completa (0 = sin calibrar)
  float segundosBajar = 0;         // tiempo de bajada completa (0 = igual que subir + 1 s)
} cfg;

// Posición estimada por tiempo: 0 = cerrada, 1 = abierta
float posTiempo = 0;
float posInicio = 0;
uint32_t msObjetivo = 0;

Preferences memoria;
uint32_t msApertura = 0;     // cuánto tardó la última apertura completa
uint32_t msCierre = 0;       // duración calculada para el cierre en curso
bool abriendoDesdeCerrada = false;

// Reloj DS1302 (módulo MH-Real-Time Clock): guarda la hora aunque se corte todo
// DAT -> 19, CLK -> 18, RST -> 23, VCC -> 3V3, GND -> GND
ThreeWire rtcCable(19, 18, 23);  // DAT, CLK, RST
RtcDS1302<ThreeWire> rtc(rtcCable);
bool rtcOk = false;
volatile bool ntpRecienSincronizado = false;
void alSincronizarNtp(struct timeval*) { ntpRecienSincronizado = true; }

enum Estado { DESCONOCIDA, ABIERTA, CERRADA, SUBIENDO, BAJANDO, DETENIDA, TRABADA };
const char* NOMBRE_ESTADO[] = {"desconocida", "abierta", "cerrada", "subiendo", "bajando", "detenida", "trabada"};

Estado estado = DESCONOCIDA;
VL53L0X laser;
bool laserOk = false;
int sentido = 0, pwm = 0, mmActual = -1, mmRef = -1;
uint32_t tInicio = 0, tPaso = 0, tUltCambio = 0;
int reintentos = 0;
int empujones = 0;  // intentos de destrabar al abrir
bool forzado = false;  // cierre sin detección de obstáculos
bool cerrarPendiente = false;
uint32_t tReintento = 0, tChequeoCierre = 0;

// Sensores
String bidon = "sin sensor", bebedero = "sin sensor";
float bateria = 0;
int contBidon = 0, contBebedero = 0;
bool avisoBidon = false, avisoBebedero = false, avisoBateria = false;

// Agenda
int minAbrir = -1, minCerrar = -1, diaAbrir = -1, diaCerrar = -1;
bool agendaIniciada = false;

// Firebase
WiFiClientSecure fbCli;
HTTPClient fbHttp;
String idToken;
uint32_t tToken = 0;
uint32_t tProxLogin = 0, esperaLogin = 30000;  // espera creciente si falla el login
bool publicarPronto = true;
uint32_t tComando = 0, tConfig = 0, tSensores = 0, tAgenda = 0, tPublicar = 0;

// =====================================================================
// Utilidades
// =====================================================================
String urlEncode(const String& s) {
  String o;
  char h[4];
  for (size_t i = 0; i < s.length(); i++) {
    unsigned char c = s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else { snprintf(h, sizeof(h), "%%%02X", c); o += h; }
  }
  return o;
}

String hhmm(int m) {
  if (m < 0) return "--:--";
  char b[6];
  snprintf(b, sizeof(b), "%02d:%02d", (m / 60) % 24, m % 60);
  return b;
}

// Amanecer o puesta del sol (minutos desde la medianoche local), algoritmo NOAA simplificado
float solMinutos(int diaDelAnio, bool amanecer) {
  const float R = PI / 180.0;
  float lngHora = LONGITUD / 15.0;
  float t = diaDelAnio + ((amanecer ? 6 : 18) - lngHora) / 24.0;
  float M = 0.9856 * t - 3.289;
  float L = fmod(M + 1.916 * sin(M * R) + 0.020 * sin(2 * M * R) + 282.634 + 720, 360);
  float RA = fmod(atan(0.91764 * tan(L * R)) / R + 720, 360);
  RA = (RA + (floor(L / 90) * 90 - floor(RA / 90) * 90)) / 15.0;
  float sinDec = 0.39782 * sin(L * R), cosDec = cos(asin(sinDec));
  float cosH = (cos(90.833 * R) - sinDec * sin(LATITUD * R)) / (cosDec * cos(LATITUD * R));
  cosH = constrain(cosH, -1.0f, 1.0f);
  float H = (amanecer ? 360 - acos(cosH) / R : acos(cosH) / R) / 15.0;
  float T = H + RA - 0.06571 * t - 6.622;
  float local = fmod(T - lngHora + ZONA_HORARIA + 48, 24);
  return local * 60;
}

// =====================================================================
// Firebase (REST)
// =====================================================================
bool fbLogin() {
  if (tProxLogin && (int32_t)(millis() - tProxLogin) < 0) return false;  // esperando para no bloquear la cuenta
  WiFiClientSecure c;
  c.setInsecure();
  HTTPClient h;
  h.begin(c, String("https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=") + FB_API_KEY);
  h.addHeader("Content-Type", "application/json");
  JsonDocument d;
  d["email"] = FB_EMAIL;
  d["password"] = FB_PASSWORD;
  d["returnSecureToken"] = true;
  String cuerpo;
  serializeJson(d, cuerpo);
  int code = h.POST(cuerpo);
  if (code != 200) {
    Serial.printf("Firebase: no pude iniciar sesion (%d)\n", code);
    if (code > 0) {
      JsonDocument e;
      deserializeJson(e, h.getString());
      Serial.printf("  Motivo: %s\n", (const char*)(e["error"]["message"] | "desconocido"));
    }
    h.end();
    tProxLogin = millis() + esperaLogin;
    Serial.printf("  Reintento en %u s\n", (unsigned)(esperaLogin / 1000));
    esperaLogin = esperaLogin * 2 > 900000UL ? 900000UL : esperaLogin * 2;
    return false;
  }
  JsonDocument r;
  deserializeJson(r, h.getString());
  h.end();
  idToken = r["idToken"].as<String>();
  tToken = millis();
  tProxLogin = 0;
  esperaLogin = 30000;
  Serial.println("Firebase: sesion iniciada");
  return idToken.length() > 0;
}

int fb(const char* metodo, const String& ruta, const String& cuerpo = "", String* resp = nullptr) {
  if (WiFi.status() != WL_CONNECTED) return -1;
  if (idToken.isEmpty() || millis() - tToken > 50UL * 60 * 1000) {
    if (!fbLogin()) return -2;
  }
  String url = String("https://") + FB_DB_HOST + ruta + ".json?auth=" + idToken;
  fbHttp.setReuse(true);
  if (!fbHttp.begin(fbCli, url)) return -3;
  fbHttp.addHeader("Content-Type", "application/json");
  int code = fbHttp.sendRequest(metodo, cuerpo);
  if (resp && code > 0) *resp = fbHttp.getString();
  fbHttp.end();
  if (code == 401) idToken = "";
  return code;
}

void registrar(const String& txt) {
  Serial.println(txt);
  JsonDocument d;
  d["txt"] = txt;
  d["t"][".sv"] = "timestamp";
  String b;
  serializeJson(d, b);
  fb("POST", "/historial", b);
}

void avisoHttp(const String& url) {
  WiFiClientSecure c;
  c.setInsecure();
  HTTPClient h;
  h.setTimeout(10000);
  h.begin(c, url);
  int code = h.GET();
  h.end();
  if (code != 200) Serial.printf("Aviso no enviado (%d)\n", code);
}

void alerta(const String& txt) {
  registrar(txt);
  if (WiFi.status() != WL_CONNECTED) return;
  String msj = urlEncode("Gallinero: " + txt);
  if (strlen(WA_APIKEY) > 0)
    avisoHttp(String("https://api.callmebot.com/whatsapp.php?phone=") + urlEncode(WA_TELEFONO) + "&apikey=" + WA_APIKEY + "&text=" + msj);
  if (strlen(TG_TOKEN) > 0)
    avisoHttp(String("https://api.telegram.org/bot") + TG_TOKEN + "/sendMessage?chat_id=" + TG_CHAT_ID + "&text=" + msj);
}

// =====================================================================
// Láser
// =====================================================================
bool laserEncender() {
  if (laserOk) return true;
  digitalWrite(PIN_XSHUT, HIGH);
  delay(10);
  laser.setTimeout(200);
  if (!laser.init()) {
    Serial.println("Laser: NO RESPONDE");
    return false;
  }
  laser.startContinuous(50);
  laserOk = true;
  return true;
}

void laserApagar() {
  if (laserOk) laser.stopContinuous();
  digitalWrite(PIN_XSHUT, LOW);
  laserOk = false;
}

int leerMm() {
  if (!laserOk) return -1;
  uint16_t v = laser.readRangeContinuousMillimeters();
  if (laser.timeoutOccurred() || v >= 8000) return -1;
  return v;
}

int medirPosicion() {
  bool estaba = laserOk;
  if (!laserEncender()) return -1;
  int suma = 0, n = 0;
  for (int i = 0; i < 6; i++) {
    int v = leerMm();
    if (v > 0) { suma += v; n++; }
  }
  if (!estaba) laserApagar();
  return n ? suma / n : -1;
}

// Mediana de las últimas 5 lecturas: descarta saltos sueltos del láser
int hist[5];
int nHist = 0, iHist = 0;
void reiniciarFiltro() { nHist = 0; iHist = 0; }
int leerFiltrado() {
  int v = leerMm();
  if (v <= 0) return -1;
  hist[iHist] = v;
  iHist = (iHist + 1) % 5;
  if (nHist < 5) nHist++;
  int t[5];
  for (int i = 0; i < nHist; i++) t[i] = hist[i];
  for (int i = 1; i < nHist; i++) {  // orden por inserción
    int x = t[i], j = i - 1;
    while (j >= 0 && t[j] > x) { t[j + 1] = t[j]; j--; }
    t[j + 1] = x;
  }
  return t[nHist / 2];
}

int posicionPct() {
  if (mmActual < 0 || cfg.mmCerrada <= cfg.mmAbierta) return -1;
  long p = 100L * (cfg.mmCerrada - mmActual) / (cfg.mmCerrada - cfg.mmAbierta);
  return constrain(p, 0, 100);
}

Estado estadoPorPosicion(int mm) {
  if (mm < 0) return DESCONOCIDA;
  if (mm <= cfg.mmAbierta + TOL_MM) return ABIERTA;
  if (mm >= cfg.mmCerrada - TOL_MM) return CERRADA;
  return DETENIDA;
}

// =====================================================================
// Motor
// =====================================================================
void salidaMotor(int dir) {
  int d = cfg.invertir ? -dir : dir;
  digitalWrite(PIN_IN1, d > 0);
  digitalWrite(PIN_IN2, d < 0);
}

float posicionPorTiempo(uint32_t transcurrido) {
  float total = sentido > 0 ? cfg.segundosAbrir : (cfg.segundosBajar > 0 ? cfg.segundosBajar : cfg.segundosAbrir);
  if (total <= 0) return posTiempo;
  float avance = transcurrido / (total * 1000.0f);
  float p = posInicio + (sentido > 0 ? avance : -avance);
  return constrain(p, 0.0f, 1.0f);
}

void detener(Estado nuevo) {
  if (sentido) posTiempo = posicionPorTiempo(millis() - tInicio);
  if (nuevo == ABIERTA) posTiempo = 1;
  if (nuevo == CERRADA) posTiempo = 0;
  memoria.putFloat("pos", posTiempo);
  if (nuevo == ABIERTA || nuevo == CERRADA) memoria.putUChar("estado", (uint8_t)nuevo);
  else memoria.putUChar("estado", (uint8_t)DETENIDA);
  PWM_ESCRIBIR(0);
  salidaMotor(0);
  sentido = 0;
  pwm = 0;
  estado = nuevo;
  delay(150);
  int mm = leerMm();
  if (mm > 0) mmActual = mm;
  laserApagar();
  publicarPronto = true;
}

void arrancar(int dir) {
  if (sentido == -dir) {  // cambio de sentido: frenar primero
    detener(DETENIDA);
    delay(300);
  }
  if (cfg.usarLaser && !laserEncender()) {
    alerta("El laser no responde: la puerta no se mueve por seguridad.");
    return;
  }
  posInicio = posTiempo;
  msObjetivo = 0;
  if (!cfg.usarLaser) {
    if (dir > 0 && cfg.segundosAbrir > 0)
      msObjetivo = (uint32_t)((1.0f - posTiempo) * cfg.segundosAbrir * 1000);
    if (dir < 0) {
      float t = cfg.segundosBajar > 0 ? cfg.segundosBajar : (cfg.segundosAbrir > 0 ? cfg.segundosAbrir + 1 : 0);
      if (t > 0) msObjetivo = (uint32_t)(posTiempo * t * 1000) + 800;  // un poco más para que apoye
    }
    if (msObjetivo == 0 && cfg.segundosAbrir <= 0)
      registrar("Sin calibrar: toca Parar cuando llegue y anota los segundos");
    if (dir > 0 && cfg.segundosAbrir > 0 && msObjetivo < 300) {  // ya está arriba: no forzar contra el soporte
      estado = ABIERTA;
      memoria.putUChar("estado", (uint8_t)ABIERTA);
      registrar("Ya estaba abierta (si no es asi, toca 'Esta cerrada' en Ajustes)");
      publicarPronto = true;
      return;
    }
  }
  sentido = dir;
  pwm = PWM_ARRANQUE;
  PWM_ESCRIBIR(pwm);
  salidaMotor(dir);
  abriendoDesdeCerrada = dir > 0 && estado == CERRADA;
  msCierre = 0;
  if (dir < 0 && cfg.cerrarPorTiempo) {
    uint32_t base = cfg.segundosBajada > 0 ? (uint32_t)cfg.segundosBajada * 1000 : msApertura;
    if (base > 0) {
      int pct = posicionPct();
      float fr = pct >= 0 ? constrain(pct / 100.0f, 0.05f, 1.0f) : 1.0f;
      msCierre = (uint32_t)(base * fr) + 800;  // un poquito más para que apoye bien
    }
  }
  tInicio = tPaso = tUltCambio = millis();
  empujones = 0;
  forzado = false;
  reiniciarFiltro();
  mmRef = leerFiltrado();
  estado = dir > 0 ? SUBIENDO : BAJANDO;
  publicarPronto = true;
}

void controlMotor() {
  if (!sentido) return;
  uint32_t ahora = millis();

  if (!cfg.usarLaser) {  // ---- modo por tiempo ----
    if (pwm < 255 && ahora - tPaso >= 10) { tPaso = ahora; pwm = min(255, pwm + 5); PWM_ESCRIBIR(pwm); }
    if (msObjetivo > 0 && ahora - tInicio >= msObjetivo) {
      bool sube = sentido > 0;
      detener(sube ? ABIERTA : CERRADA);
      reintentos = 0;
      cerrarPendiente = false;
      registrar(sube ? "Puerta abierta" : "Puerta cerrada");
      return;
    }
    if (ahora - tInicio > 120000UL) {  // sin calibrar o algo raro: no más de 2 minutos
      detener(TRABADA);
      alerta("El motor anduvo 2 minutos y se corto. Calibra los tiempos en Ajustes.");
    }
    return;
  }

  if (pwm < 255 && ahora - tPaso >= 10) {  // arranque suave
    tPaso = ahora;
    pwm = min(255, pwm + 5);
    PWM_ESCRIBIR(pwm);
  }

  int mm = leerFiltrado();
  if (mm > 0) {
    mmActual = mm;
    // Avance real: solo cuenta si supera la mejor marca en el sentido del movimiento
    // (el ruido del láser sube y baja unos mm y antes reiniciaba el contador)
    bool avanza = sentido < 0 ? (mm > mmRef + 5) : (mm < mmRef - 5);
    if (mmRef < 0 || avanza) { mmRef = mm; tUltCambio = ahora; }
  }

  if (sentido > 0 && mm > 0 && mm <= cfg.mmAbierta) {
    uint32_t dur = ahora - tInicio;
    detener(ABIERTA);
    if (abriendoDesdeCerrada && empujones == 0 && dur > 3000) {  // apertura completa y limpia: aprende el tiempo
      msApertura = dur;
      memoria.putUInt("msApertura", msApertura);
    }
    registrar("Puerta abierta (" + String(dur / 1000.0, 1) + " s)");
    return;
  }

  if (sentido < 0 && msCierre > 0 && ahora - tInicio >= msCierre) {  // cierre por tiempo
    detener(CERRADA);
    reintentos = 0;
    cerrarPendiente = false;
    registrar("Puerta cerrada por tiempo (" + String(msCierre / 1000.0, 1) + " s)");
    return;
  }

  if (sentido < 0 && mm > 0 && mm >= cfg.mmCerrada - 3) {  // llegó abajo (medida filtrada)
    detener(CERRADA);
    reintentos = 0;
    cerrarPendiente = false;
    registrar("Puerta cerrada");
    return;
  }

  if (ahora - tInicio > TIEMPO_MAX_MS) {
    detener(TRABADA);
    alerta("La puerta tardo demasiado y se corto el motor. Revisa el mecanismo.");
    return;
  }

  bool sinDeteccion = sentido < 0 && (forzado || !cfg.detectarObstaculo);
  uint32_t espera = sinDeteccion ? 15000 : (sentido < 0 ? (uint32_t)cfg.segundosCerrar * 1000 : QUIETO_MS);
  bool quieta = ahora - tInicio > GRACIA_MS && ahora - tUltCambio > espera;
  if (!quieta) return;

  if (sentido > 0) {
    if (empujones < 3) {  // se enganchó un patín: retrocede un poco y vuelve a empujar
      empujones++;
      registrar("Se engancho al abrir, destrabando (" + String(empujones) + "/3)");
      salidaMotor(-1);
      PWM_ESCRIBIR(255);
      delay(350);
      salidaMotor(0);
      delay(150);
      salidaMotor(1);
      pwm = 255;
      PWM_ESCRIBIR(pwm);
      tInicio = tUltCambio = millis() - GRACIA_MS + 1500;  // vuelve a medir enseguida
      return;
    }
    detener(TRABADA);
    alerta("La puerta se trabo al abrir.");
    return;
  }

  // Bajando y se frenó
  if (sinDeteccion && mmActual < cfg.mmCerrada - TOL_MM) {  // 15 s sin bajar: no insistir
    detener(TRABADA);
    alerta("La puerta no pudo bajar (15 s sin moverse). Revisa las guias.");
    return;
  }
  if (mmActual >= cfg.mmCerrada - TOL_MM) {
    detener(CERRADA);
    reintentos = 0;
    cerrarPendiente = false;
    registrar("Puerta cerrada");
    return;
  }

  reintentos++;
  detener(DETENIDA);
  if (reintentos <= MAX_REINTENTOS) {
    registrar("Algo freno la puerta al cerrar. Abro y reintento en 1 minuto (" + String(reintentos) + "/" +
              String(MAX_REINTENTOS) + ").");
    cerrarPendiente = true;
    tReintento = millis();
  } else {
    alerta("La puerta no pudo cerrar despues de " + String(MAX_REINTENTOS) + " intentos. Queda abierta: revisa el gallinero.");
    reintentos = 0;
    cerrarPendiente = false;
  }
  arrancar(1);
}

void abrir(const char* motivo) {
  cerrarPendiente = false;
  reintentos = 0;
  registrar(motivo);
  arrancar(1);
}

void cerrar(const char* motivo) {
  reintentos = 0;
  registrar(motivo);
  arrancar(-1);
}

// =====================================================================
// Cámara: foto de la Foscam subida a Firebase en base64 (sin guardarla entera en memoria)
// =====================================================================
void subirFoto() {
  WiFiClient cam;
  HTTPClient hc;
  String url = String("http://") + cfg.camIp + ":" + CAM_PORT + "/cgi-bin/CGIProxy.fcgi?cmd=snapPicture2&usr=" +
               urlEncode(CAM_USER) + "&pwd=" + urlEncode(CAM_PASS);
  hc.begin(cam, url);
  hc.setTimeout(8000);
  int code = hc.GET();
  int len = hc.getSize();
  if (code != 200 || len <= 0 || len > 300000) {
    registrar("No se pudo sacar la foto (camara: " + String(code) + ")");
    hc.end();
    return;
  }
  if (idToken.isEmpty() && !fbLogin()) { hc.end(); return; }

  WiFiClientSecure fs;
  fs.setInsecure();
  if (!fs.connect(FB_DB_HOST, 443)) { hc.end(); return; }

  size_t largoB64 = ((len + 2) / 3) * 4;
  String ini = "{\"img\":\"", fin = "\",\"t\":{\".sv\":\"timestamp\"}}";
  size_t total = ini.length() + largoB64 + fin.length();
  fs.print("PUT /foto.json?auth=" + idToken + " HTTP/1.1\r\nHost: " + FB_DB_HOST +
           "\r\nContent-Type: application/json\r\nContent-Length: " + String((unsigned)total) +
           "\r\nConnection: close\r\n\r\n");
  fs.print(ini);

  auto* s = hc.getStreamPtr();
  static uint8_t ent[768], sal[1028];
  int resto = len;
  while (resto > 0) {
    int quiero = min(resto, 768);  // múltiplo de 3 salvo el último bloque
    int n = s->readBytes(ent, quiero);
    if (n != quiero) break;
    size_t largo = 0;
    mbedtls_base64_encode(sal, sizeof(sal), &largo, ent, n);
    fs.write(sal, largo);
    resto -= n;
  }
  fs.print(fin);
  uint32_t t0 = millis();
  while (!fs.available() && millis() - t0 < 10000) delay(10);
  String linea = fs.readStringUntil('\n');
  fs.stop();
  hc.end();
  if (resto != 0 || linea.indexOf(" 200") < 0) registrar("Error al subir la foto");
}

// =====================================================================
// Sensores
// =====================================================================
void leerSensores() {
  if (cfg.usarBidon) {
    bool hayAgua = digitalRead(PIN_BIDON) == HIGH;
    bidon = hayAgua ? "ok" : "bajo";
    contBidon = hayAgua ? 0 : contBidon + 1;
    if (hayAgua) avisoBidon = false;
    if (contBidon >= 30 && !avisoBidon) {  // 5 minutos seguidos
      avisoBidon = true;
      alerta("El bidon de agua esta bajo.");
    }
  } else bidon = "sin sensor";

  if (cfg.usarBebedero) {
    digitalWrite(PIN_BEB_OUT, HIGH);  // pulso corto para no gastar los tornillos
    delayMicroseconds(500);
    int v = analogRead(PIN_BEB_IN);
    digitalWrite(PIN_BEB_OUT, LOW);
    bool hayAgua = v > cfg.umbralBebedero;
    bebedero = hayAgua ? "ok" : "seco";
    contBebedero = hayAgua ? 0 : contBebedero + 1;
    if (hayAgua) avisoBebedero = false;
    if (contBebedero >= 30 && !avisoBebedero) {
      avisoBebedero = true;
      alerta("El bebedero no tiene agua.");
    }
  } else bebedero = "sin sensor";

  bateria = analogReadMilliVolts(PIN_BAT) * 2 / 1000.0;
  if (bateria > 1 && bateria < 3.4 && !avisoBateria) {
    avisoBateria = true;
    alerta("Bateria baja (" + String(bateria, 2) + " V). Puede haberse cortado la luz.");
  }
  if (bateria > 3.7) avisoBateria = false;
}

// =====================================================================
// Pulsador manual: abre, cierra o para (funciona sin internet)
// =====================================================================
bool botonAntes = HIGH;
uint32_t tBoton = 0;

void revisarBoton() {
  bool b = digitalRead(PIN_BOTON);
  if (b == botonAntes || millis() - tBoton < 60) return;  // antirrebote
  tBoton = millis();
  botonAntes = b;
  if (b != LOW) return;  // actúa al apretar
  if (sentido) {
    cerrarPendiente = false;
    detener(DETENIDA);
    registrar("Parada con el boton");
  } else if (estado == ABIERTA) {
    cerrar("Cierre con el boton");
  } else {
    abrir("Apertura con el boton");
  }
}

// =====================================================================
// Agenda por amanecer y atardecer
// =====================================================================
void agenda() {
  struct tm t;
  if (!getLocalTime(&t, 10)) return;
  int dia = t.tm_yday + 1;
  int ahora = t.tm_hour * 60 + t.tm_min;
  if (cfg.horarioFijo) {
    minAbrir = cfg.fijoAbrir;
    minCerrar = cfg.fijoCerrar;
  } else {
    minAbrir = lround(solMinutos(dia, true)) + cfg.margenAbrir;
    minCerrar = lround(solMinutos(dia, false)) + cfg.margenCerrar;
  }
  bool deberiaAbierta = ahora >= minAbrir && ahora < minCerrar;

  if (!agendaIniciada) {  // al arrancar: dejar la puerta como corresponde a esta hora
    agendaIniciada = true;
    diaAbrir = ahora >= minAbrir ? dia : -1;
    diaCerrar = ahora >= minCerrar ? dia : -1;
    if (cfg.automatico && sentido == 0) {
      if (deberiaAbierta && estado != ABIERTA) abrir("Al encender: abro porque es de dia");
      if (!deberiaAbierta && estado != CERRADA) {
        cerrar("Al encender: cierro porque es de noche");
        tChequeoCierre = millis();
      }
    }
    return;
  }

  if (!cfg.automatico) return;
  if (deberiaAbierta && diaAbrir != dia) {
    diaAbrir = dia;
    if (estado != ABIERTA && sentido == 0) abrir("Apertura automatica");
  }
  if (ahora >= minCerrar && diaCerrar != dia) {
    diaCerrar = dia;
    if (estado != CERRADA && sentido == 0) cerrar("Cierre automatico");
    tChequeoCierre = millis();
  }
}

// =====================================================================
// Comunicación con la app
// =====================================================================
void leerConfig() {
  String r;
  if (fb("GET", "/config", "", &r) != 200 || r == "null") return;
  JsonDocument d;
  if (deserializeJson(d, r)) return;
  cfg.automatico = d["automatico"] | cfg.automatico;
  cfg.margenAbrir = d["margenAbrir"] | cfg.margenAbrir;
  cfg.margenCerrar = d["margenCerrar"] | cfg.margenCerrar;
  cfg.mmAbierta = d["mmAbierta"] | cfg.mmAbierta;
  cfg.mmCerrada = d["mmCerrada"] | cfg.mmCerrada;
  cfg.invertir = d["invertir"] | cfg.invertir;
  cfg.usarBidon = d["usarBidon"] | cfg.usarBidon;
  cfg.usarBebedero = d["usarBebedero"] | cfg.usarBebedero;
  cfg.umbralBebedero = d["umbralBebedero"] | cfg.umbralBebedero;
  cfg.horarioFijo = String(d["modoHorario"] | (cfg.horarioFijo ? "fijo" : "sol")) == "fijo";
  int h1, m1, h2, m2;
  if (sscanf(d["horaAbrir"] | "", "%d:%d", &h1, &m1) == 2) cfg.fijoAbrir = h1 * 60 + m1;
  if (sscanf(d["horaCerrar"] | "", "%d:%d", &h2, &m2) == 2) cfg.fijoCerrar = h2 * 60 + m2;
  cfg.detectarObstaculo = d["detectarObstaculo"] | cfg.detectarObstaculo;
  cfg.usarLaser = d["usarLaser"] | cfg.usarLaser;
  cfg.segundosAbrir = constrain((float)(d["segundosAbrir"] | cfg.segundosAbrir), 0.0f, 300.0f);
  cfg.segundosBajar = constrain((float)(d["segundosCerrar2"] | cfg.segundosBajar), 0.0f, 300.0f);
  cfg.cerrarPorTiempo = d["cerrarPorTiempo"] | cfg.cerrarPorTiempo;
  cfg.segundosBajada = constrain((int)(d["segundosBajada"] | cfg.segundosBajada), 0, 300);
  cfg.segundosCerrar = constrain((int)(d["segundosCerrar"] | cfg.segundosCerrar), 2, 15);
  const char* ip = d["camIp"] | "";
  if (strlen(ip) >= 7) cfg.camIp = ip;
}

void revisarComando() {
  String r;
  if (fb("GET", "/comando", "", &r) != 200 || r == "null") return;
  JsonDocument d;
  if (deserializeJson(d, r)) return;
  fb("DELETE", "/comando");
  String accion = d["accion"] | "";
  if (accion == "abrir") abrir("Apertura desde la app");
  else if (accion == "cerrar") cerrar("Cierre desde la app");
  else if (accion == "forzarCierre") { cerrar("Cierre forzado desde la app"); forzado = true; }
  else if (accion == "parar") {
    if (sentido) {
      float seg = (millis() - tInicio) / 1000.0f;
      bool subia = sentido > 0;
      cerrarPendiente = false;
      detener(DETENIDA);
      registrar(String("Parada desde la app a los ") + String(seg, 1) + " s " + (subia ? "subiendo" : "bajando"));
    }
  } else if (accion == "foto") subirFoto();
  else if (accion == "marcarCerrada") { posTiempo = 0; detener(CERRADA); registrar("Marcada como cerrada"); }
  else if (accion == "marcarAbierta") { posTiempo = 1; detener(ABIERTA); registrar("Marcada como abierta"); }
  else if (accion == "medir") { mmActual = medirPosicion(); publicarPronto = true; }
  else if (accion == "probarAviso") alerta("Prueba de aviso desde la app.");
  else if (accion == "reiniciar") { registrar("Reinicio desde la app"); delay(500); ESP.restart(); }
}

void publicar() {
  JsonDocument d;
  d["puerta"] = NOMBRE_ESTADO[estado];
  d["mm"] = mmActual;
  d["posicion"] = estado == CERRADA ? 0 : estado == ABIERTA ? 100 : (cfg.usarLaser ? posicionPct() : (int)lround(posTiempo * 100));
  d["usaLaser"] = cfg.usarLaser;
  d["bidon"] = bidon;
  d["bebedero"] = bebedero;
  d["bateria"] = bateria > 1 ? round(bateria * 100) / 100.0 : -1;
  d["rssi"] = WiFi.RSSI();
  d["abre"] = hhmm(minAbrir);
  d["cierra"] = hhmm(minCerrar);
  d["automatico"] = cfg.automatico;
  d["modoHorario"] = cfg.horarioFijo ? "fijo" : "sol";
  d["segApertura"] = msApertura ? round(msApertura / 100.0) / 10.0 : 0;
  d["reloj"] = rtc.IsDateTimeValid() && rtc.GetDateTime().Year() >= 2025 ? "DS1302 con hora" : "DS1302 sin hora";
  d["reintentoPendiente"] = cerrarPendiente;
  d["version"] = VERSION;
  d["ultimoContacto"][".sv"] = "timestamp";
  String b;
  serializeJson(d, b);
  if (fb("PATCH", "/estado", b) == 200) publicarPronto = false;
  tPublicar = millis();
}

// =====================================================================
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nPuerta del gallinero " VERSION);

  pinMode(PIN_IN1, OUTPUT);
  pinMode(PIN_IN2, OUTPUT);
  pinMode(PIN_XSHUT, OUTPUT);
  pinMode(PIN_BIDON, INPUT);
  pinMode(PIN_BOTON, INPUT_PULLUP);
  pinMode(PIN_BEB_OUT, OUTPUT);
  digitalWrite(PIN_BEB_OUT, LOW);
  PWM_INICIAR();
  salidaMotor(0);
  PWM_ESCRIBIR(0);
  digitalWrite(PIN_XSHUT, LOW);
  Wire.begin(21, 22);
  memoria.begin("puerta", false);
  msApertura = memoria.getUInt("msApertura", 0);

  rtc.Begin();
  if (rtc.GetIsWriteProtected()) rtc.SetIsWriteProtected(false);
  if (!rtc.GetIsRunning()) rtc.SetIsRunning(true);
  {
    RtcDateTime t = rtc.GetDateTime();
    rtcOk = true;  // el DS1302 no confirma su presencia; se valida por la fecha
    if (rtc.IsDateTimeValid() && t.Year() >= 2025 && t.Year() < 2100) {
      struct timeval tv = {(time_t)t.Unix32Time(), 0};  // guarda la hora UTC
      settimeofday(&tv, nullptr);
      Serial.printf("Reloj DS1302: hora cargada (%04u-%02u-%02u %02u:%02u UTC)\n", t.Year(), t.Month(), t.Day(), t.Hour(), t.Minute());
    } else {
      Serial.println("Reloj DS1302: sin hora valida (se ajusta con internet; si sigue, revisar cables)");
    }
  }

  mmActual = medirPosicion();
  estado = estadoPorPosicion(mmActual);
  Serial.printf("Posicion al encender: %d mm (%s)\n", mmActual, NOMBRE_ESTADO[estado]);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) delay(500);
  Serial.println(WiFi.status() == WL_CONNECTED ? "WiFi conectado: " + WiFi.localIP().toString() : String("Sin WiFi, sigo igual"));

  sntp_set_time_sync_notification_cb(alSincronizarNtp);
  ArduinoOTA.setHostname("gallinero");
  ArduinoOTA.setPassword(OTA_PASS);  // en secrets.h
  ArduinoOTA.onStart([]() { salidaMotor(0); PWM_ESCRIBIR(0); });  // por seguridad, motor quieto
  ArduinoOTA.begin();
  configTzTime("<-03>3", "pool.ntp.org", "time.google.com");
  setenv("TZ", "<-03>3", 1);
  tzset();
  fbCli.setInsecure();
  leerConfig();
  estado = estadoPorPosicion(mmActual);
  {
    posTiempo = memoria.getFloat("pos", 0);
    Estado guardado = (Estado)memoria.getUChar("estado", (uint8_t)DESCONOCIDA);
    if (!cfg.usarLaser) estado = guardado;  // sin láser: manda lo guardado
    if ((estado == DETENIDA || estado == DESCONOCIDA) && (guardado == ABIERTA || guardado == CERRADA)) {
      estado = guardado;  // el láser puede leer mal con sol; confío en cómo quedó la última vez
      Serial.printf("Estado guardado: %s\n", NOMBRE_ESTADO[estado]);
    }
  }
  registrar("Encendido (version " VERSION ")");
}

void loop() {
  ArduinoOTA.handle();  // actualizaciones por WiFi
  controlMotor();
  revisarBoton();
  uint32_t ahora = millis();

  if (ahora - tComando > 3000) { tComando = ahora; revisarComando(); }
  if (publicarPronto) publicar();
  if (sentido) return;  // mientras se mueve, solo motor y comandos

  if (ntpRecienSincronizado) {
    ntpRecienSincronizado = false;
    if (rtcOk) {
      RtcDateTime t;
      t.InitWithUnix32Time((uint32_t)time(nullptr));
      rtc.SetDateTime(t);
      Serial.println("Reloj DS1302: hora actualizada por internet");
    }
  }
  if (ahora - tConfig > 60000) { tConfig = ahora; leerConfig(); }
  if (ahora - tSensores > 10000) { tSensores = ahora; leerSensores(); }
  if (ahora - tAgenda > 20000) { tAgenda = ahora; agenda(); }
  if (ahora - tPublicar > 30000) publicar();

  if (cerrarPendiente && estado == ABIERTA && ahora - tReintento > 60000) {
    cerrarPendiente = false;
    registrar("Reintento de cierre");
    arrancar(-1);
  }
  if (tChequeoCierre && ahora - tChequeoCierre > 5UL * 60000) {
    tChequeoCierre = 0;
    if (estado != CERRADA && !cerrarPendiente)
      alerta("Ya paso la hora de cierre y la puerta no esta cerrada.");
  }
}
