// Puerta del gallinero - prueba de banco (Wemos D1 mini / ESP8266)
// L298N + motor RobotGroup + láser VL53L0X
// Librería: "VL53L0X" de Pololu. Placa: "LOLIN(WEMOS) D1 R2 & mini"
//
// Comandos por el monitor serie (115200 baudios):
//   s = subir   b = bajar   p = parar   l = mostrar/ocultar láser

#include <Wire.h>
#include <VL53L0X.h>

// ---- Pines (D1 mini) ----
const int PIN_ENA   = D5;   // GPIO14 - PWM (sacar el jumper de ENA del L298N)
const int PIN_IN1   = D6;   // GPIO12
const int PIN_IN2   = D7;   // GPIO13
const int PIN_XSHUT = D0;   // GPIO16 - enciende/apaga el láser
// I2C del láser: SDA = D2 (GPIO4), SCL = D1 (GPIO5)
// No usar D3, D4 ni D8: son pines de arranque.

const uint32_t TIEMPO_MAX_MS = 40000;  // corte de seguridad
const int PWM_MAX  = 255;
const int PWM_PASO = 5;                // arranque suave ~0,5 s

VL53L0X laser;
bool laserOk = false, mostrarLaser = false;
int sentido = 0, pwmActual = 0;
uint32_t inicioMov = 0, ultimoPaso = 0, ultimaLectura = 0;

void motor(int dir) {
  sentido = dir;
  pwmActual = 0;
  analogWrite(PIN_ENA, 0);
  digitalWrite(PIN_IN1, dir > 0 ? HIGH : LOW);
  digitalWrite(PIN_IN2, dir < 0 ? HIGH : LOW);
  inicioMov = millis();
  Serial.println(dir == 0 ? "Motor: parado" : dir > 0 ? "Motor: subiendo" : "Motor: bajando");
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.print("\nInicio. Motivo del reinicio: ");
  Serial.println(ESP.getResetReason());   // si se reinicia al mover el motor, avisa acá

  pinMode(PIN_IN1, OUTPUT);
  pinMode(PIN_IN2, OUTPUT);
  pinMode(PIN_XSHUT, OUTPUT);
  analogWriteRange(255);
  analogWriteFreq(1000);
  motor(0);

  Wire.begin(D2, D1);
  digitalWrite(PIN_XSHUT, HIGH);
  delay(10);
  laser.setTimeout(500);
  laserOk = laser.init();
  if (laserOk) laser.startContinuous(50);
  Serial.println(laserOk ? "Laser: OK" : "Laser: NO RESPONDE (revisar cables)");
  Serial.println("Comandos: s = subir, b = bajar, p = parar, l = laser");
}

void loop() {
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 's') motor(1);
    else if (c == 'b') motor(-1);
    else if (c == 'p') motor(0);
    else if (c == 'l') {
      mostrarLaser = !mostrarLaser;
      Serial.println(mostrarLaser ? "Mostrando laser" : "Laser oculto");
    }
  }

  uint32_t ahora = millis();

  if (sentido != 0 && pwmActual < PWM_MAX && ahora - ultimoPaso >= 10) {
    ultimoPaso = ahora;
    pwmActual = min(PWM_MAX, pwmActual + PWM_PASO);
    analogWrite(PIN_ENA, pwmActual);
  }

  if (sentido != 0 && ahora - inicioMov > TIEMPO_MAX_MS) {
    Serial.println("Corte por tiempo maximo");
    motor(0);
  }

  if (laserOk && (mostrarLaser || sentido != 0) && ahora - ultimaLectura >= 100) {
    ultimaLectura = ahora;
    uint16_t mm = laser.readRangeContinuousMillimeters();
    if (laser.timeoutOccurred()) Serial.println("Laser: timeout");
    else Serial.printf("Distancia: %u mm\n", mm);
  }

  yield();
}
