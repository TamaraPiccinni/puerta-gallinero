// Puerta del gallinero - prueba de banco
// ESP32 + L298N + motor RobotGroup + láser VL53L0X
// Librería necesaria: "VL53L0X" de Pololu (Gestor de librerías)
// Placa: ESP32 Dev Module (core de Arduino-ESP32 3.x)
//
// Comandos por el monitor serie (115200 baudios):
//   s = subir   b = bajar   p = parar   l (o 1) = mostrar/ocultar láser

#include <Wire.h>
#include <VL53L0X.h>
#include <esp_system.h>

// ---- Pines ----
const int PIN_ENA   = 25;   // PWM del L298N (sacar el jumper de ENA)
const int PIN_IN1   = 26;
const int PIN_IN2   = 27;
const int PIN_XSHUT = 4;    // enciende/apaga el láser
// I2C del láser: SDA = 21, SCL = 22

// ---- Ajustes ----
const uint32_t TIEMPO_MAX_MS = 40000;  // corte de seguridad del motor
const int PWM_MAX   = 255;
const int PWM_PASO  = 5;               // arranque suave: ~0,5 s hasta el máximo

// Compatibilidad con el core de ESP32 2.x y 3.x
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  #define PWM_INICIAR()  ledcAttach(PIN_ENA, 1000, 8)
  #define PWM_ESCRIBIR(v) ledcWrite(PIN_ENA, (v))
#else
  #define PWM_INICIAR()  do { ledcSetup(0, 1000, 8); ledcAttachPin(PIN_ENA, 0); } while (0)
  #define PWM_ESCRIBIR(v) ledcWrite(0, (v))
#endif

VL53L0X laser;
bool laserOk = false;
bool mostrarLaser = false;

int sentido = 0;            // 1 sube, -1 baja, 0 parado
int pwmActual = 0;
uint32_t inicioMov = 0, ultimoPaso = 0, ultimaLectura = 0;

void motor(int dir) {
  sentido = dir;
  pwmActual = 0;
  PWM_ESCRIBIR(0);
  digitalWrite(PIN_IN1, dir > 0 ? HIGH : LOW);
  digitalWrite(PIN_IN2, dir < 0 ? HIGH : LOW);
  inicioMov = millis();
  if (dir == 0)      Serial.println("Motor: parado");
  else if (dir > 0)  Serial.println("Motor: subiendo");
  else               Serial.println("Motor: bajando");
}

void encenderLaser(bool on) {
  digitalWrite(PIN_XSHUT, on ? HIGH : LOW);
  if (!on) { laserOk = false; return; }
  delay(10);
  laser.setTimeout(500);
  laserOk = laser.init();
  if (laserOk) laser.startContinuous(50);
  Serial.println(laserOk ? "Laser: OK" : "Laser: NO RESPONDE (revisar cables)");
}

void setup() {
  Serial.begin(115200);
  delay(300);

  // Si el ESP32 se reinicia al arrancar el motor, acá aparece "BROWNOUT"
  esp_reset_reason_t r = esp_reset_reason();
  Serial.printf("\nInicio. Motivo del reinicio: %s\n",
                r == ESP_RST_BROWNOUT ? "BROWNOUT (cae la tension al arrancar el motor)"
              : r == ESP_RST_POWERON  ? "encendido normal"
              : "otro");

  pinMode(PIN_IN1, OUTPUT);
  pinMode(PIN_IN2, OUTPUT);
  pinMode(PIN_XSHUT, OUTPUT);
  PWM_INICIAR();                  // 1 kHz, 8 bits
  motor(0);

  Wire.begin(21, 22);
  encenderLaser(true);

  Serial.println("Comandos: s = subir, b = bajar, p = parar, l o 1 = laser");
}

void loop() {
  // ---- Comandos ----
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 's' || c == 'S') motor(1);
    else if (c == 'b' || c == 'B') motor(-1);
    else if (c == 'p' || c == 'P') motor(0);
    else if (c == 'l' || c == 'L' || c == '1') {
      mostrarLaser = !mostrarLaser;
      Serial.println(mostrarLaser ? "Mostrando laser" : "Laser oculto");
    }
  }

  uint32_t ahora = millis();

  // ---- Arranque suave ----
  if (sentido != 0 && pwmActual < PWM_MAX && ahora - ultimoPaso >= 10) {
    ultimoPaso = ahora;
    pwmActual = min(PWM_MAX, pwmActual + PWM_PASO);
    PWM_ESCRIBIR(pwmActual);
  }

  // ---- Corte de seguridad ----
  if (sentido != 0 && ahora - inicioMov > TIEMPO_MAX_MS) {
    Serial.println("Corte por tiempo maximo");
    motor(0);
  }

  // ---- Lectura del láser ----
  if (laserOk && (mostrarLaser || sentido != 0) && ahora - ultimaLectura >= 100) {
    ultimaLectura = ahora;
    uint16_t mm = laser.readRangeContinuousMillimeters();
    if (laser.timeoutOccurred()) Serial.println("Laser: timeout");
    else Serial.printf("Distancia: %u mm\n", mm);
  }
}
