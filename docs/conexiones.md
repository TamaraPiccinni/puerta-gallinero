# Conexiones

## Energía

| Desde | Hacia |
|---|---|
| Baterías 2 × 18650 en paralelo + / − | B+ / B− del FM5324 |
| Cargador Samsung 5 V 2 A | USB-C del FM5324 |
| FM5324 5V+ | VIN (5V) del ESP32 y IN+ del CN6009 |
| FM5324 5V− | GND del ESP32 y IN− del CN6009 |
| Capacitor 2200 µF 16 V | entre 5V (+) y GND (−) del ESP32 |
| CN6009 OUT+ (ajustado a 12 V sin carga) | borne 12V del L298N |
| CN6009 OUT− | borne GND (medio) del L298N |
| L298N OUT1 / OUT2 | motor, con un cerámico 104 (100 nF) entre sus bornes |

Durante las pruebas con la compu, el ESP32 se alimenta solo por USB: no conectar a la vez el FM5324 a su VIN.

## Control

| ESP32 | Hacia |
|---|---|
| GND | GND (medio) del L298N |
| GPIO 25 | ENA del L298N (sacar el jumper; usar el pin de adentro, no el de 5 V) |
| GPIO 26 | IN1 |
| GPIO 27 | IN2 |
| 3V3 | VIN del VL53L0X |
| GND | GND del VL53L0X |
| GPIO 21 | SDA del VL53L0X |
| GPIO 22 | SCL del VL53L0X |
| GPIO 4 | X (XSHUT) del VL53L0X |

IN3, IN4 y ENB del L298N no se usan (el jumper de ENB queda puesto).

## Reservados para más adelante

| ESP32 | Uso |
|---|---|
| GPIO 35 | sensor de nivel XKC-Y25 del bidón (con divisor 27 kΩ / 10 kΩ si se alimenta a 12 V) |
| GPIO 32 / 33 | sonda de dos tornillos del bebedero |
