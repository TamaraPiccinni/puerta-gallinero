# Puerta automática para el gallinero

Puerta tipo guillotina para el gallinero de casa: sube a la mañana y baja a la noche según la hora del amanecer y el atardecer, con control manual desde el celular.

- **Mecánica:** chapa de aluminio de 246 × 360 mm que corre en dos guías C de estantería, movida por una varilla roscada 1/2" Whitworth (husillo) y engranajes impresos 48:16.
- **Electrónica:** ESP32 + puente H L298N + motorreductor RobotGroup (1,5-12 V) + sensor láser VL53L0X para la posición de la hoja.
- **Energía:** cargador de celular 5 V 2 A → módulo power bank FM5324 con 2 × 18650 en paralelo (respaldo ante cortes) → ESP32 (5 V) y elevador CN6009 a 12 V para el motor.
- **Piezas impresas:** PETG en Bambu Lab A1 Mini.

## Estructura

```
firmware/
  puerta/                 firmware completo (PlatformIO): horario, Firebase, sensores, avisos
  prueba_banco_esp32/     sketch de prueba de banco (motor + láser) para ESP32
  prueba_banco_d1mini/    misma prueba para Wemos D1 mini (ESP8266), de reserva
app/                      app web instalable para el celular (Firebase Hosting)
cad/
  stl/                    piezas listas para imprimir
  scripts/                generadores paramétricos (Python + manifold3d)
docs/
  conexiones.md           mapa de conexiones
  materiales.md           lista de materiales
  impresion.md            qué imprimir, cuántas y con qué ajustes
  app.md                  puesta en marcha de Firebase, la app, Telegram y el firmware
firebase.json, database.rules.ejemplo.json   publicación de la app y modelo de reglas de la base
```

## Estado

- [x] Diseño mecánico (husillo, carro con juego anti-aplastamiento, patines, soporte superior)
- [x] Marco de madera y guías
- [x] Prueba de banco: láser
- [x] Prueba de banco: motor (el RobotGroup falló; se usa otro motor)
- [ ] Montaje de la mecánica
- [x] Firmware completo escrito (falta probarlo en el ESP32)
- [x] App para el celular escrita (falta crear el proyecto de Firebase y publicarla)
- [ ] Sensores de agua (bidón y bebedero)
- [ ] Cámara Foscam en la app

## Seguridad de la puerta

El carro del husillo tiene 25 mm de juego: al bajar, la chapa cae por su propio peso y el motor nunca la empuja contra una gallina. El láser detecta si la chapa se frena y el firmware vuelve a subir y reintenta. Al final del recorrido el carro aprieta la chapa contra el umbral y, como la rosca no se puede mover desde afuera, queda trabada contra comadrejas.
