# App y firmware completo: puesta en marcha

```
Celular (app web instalable, Firebase Hosting)
      ⇅  Firebase Realtime Database (plan gratuito Spark)
ESP32 en el gallinero ── WiFi de casa ── Foscam 192.168.1.170:88
      └── avisos por Telegram
```

## 1. Proyecto de Firebase (una sola vez)

1. Entrar a https://console.firebase.google.com y crear el proyecto `puerta-gallinero` (ID `puerta-gallinero-49555`, sin Analytics).
2. **Authentication > Método de acceso:** activar **Google** y **Correo electrónico/contraseña**.
3. **Authentication > Usuarios > Agregar usuario:** crear el usuario del ESP32 (por ejemplo `esp32@gallinero.local` con una clave larga). Copiar su **UID**.
4. **Realtime Database > Crear base de datos** (ubicación `us-central1`, modo bloqueado).
5. En la pestaña **Reglas** de la base, pegar `database.rules.ejemplo.json` con el UID del ESP32 y tu correo de Google, y **Publicar**. Las reglas reales se manejan solo en la consola (no se suben al repo, que es público).
6. **Configuración del proyecto > General > Tus apps > Web (</>):** registrar la app y copiar `apiKey` y `appId` en `app/config.js`.

## 2. Publicar la app y las reglas

En la terminal de VS Code, desde la carpeta del repo:

```
npm install -g firebase-tools
firebase login
firebase deploy
```

Eso sube la app (`app/`) a Firebase Hosting. La app queda en `https://puerta-gallinero-49555.web.app`. En el celular: abrirla en Chrome, menú de tres puntos > **Agregar a pantalla principal** (o "Instalar app").

## 3. Avisos por WhatsApp (CallMeBot)

Servicio gratuito para uso personal: te manda mensajes a tu propio WhatsApp.

1. Entrar a https://www.callmebot.com/blog/free-api-whatsapp-messages/ y agendar el número del bot que figura ahí.
2. Mandarle por WhatsApp: `I allow callmebot to send me messages`
3. Responde con tu **APIKEY**. Ponerla en `WA_APIKEY` y tu número en `WA_TELEFONO` (formato +549…) en `secrets.h`.
4. En la app, Ajustes > **Mandar aviso de prueba**.

Si no llega la clave en 2 minutos, probar de nuevo al día siguiente. Es un servicio de terceros: si algún día deja de andar, queda Telegram como respaldo.

La app además muestra las alertas en rojo arriba de todo y, si le das permiso, una notificación del celular cuando la tenés abierta. Las notificaciones con la app cerrada necesitarían el plan Blaze de Firebase (pide tarjeta), por eso los avisos van por WhatsApp.

## 3 bis. Avisos por Telegram (opcional)

1. En Telegram, hablarle a **@BotFather**, mandar `/newbot` y seguir los pasos. Al final da un **token**.
2. Mandarle cualquier mensaje al bot nuevo.
3. Abrir en el navegador `https://api.telegram.org/botTOKEN/getUpdates` (con el token) y buscar `"chat":{"id": ...}`. Ese número es el **chat id**.

Avisos que manda: la puerta no cerró a la hora, se trabó, falló 3 veces al cerrar, láser sin respuesta, bidón bajo, bebedero seco y batería baja.

## 4. Firmware con PlatformIO

1. En VS Code instalar la extensión **PlatformIO IDE**.
2. Abrir la carpeta `firmware/puerta`.
3. Copiar `include/secrets.example.h` como `include/secrets.h` y completar WiFi, Firebase, cámara y Telegram. **Ese archivo no se sube a GitHub.**
4. Conectar el ESP32 por USB y usar **Upload** (flecha en la barra de abajo) y después **Monitor** (enchufe).

## 5. Primera calibración (desde Ajustes en la app)

1. Subir la puerta a mano hasta arriba, tocar **Medir** y después **Usar medida actual** en *Abierta*.
2. Bajarla hasta el umbral, **Medir** y **Usar medida actual** en *Cerrada*. Guardar.
3. Probar **Abrir ahora**. Si baja en vez de subir, tocar **Parar**, marcar *Invertir sentido del motor* y guardar.
4. Ajustar los minutos después del amanecer y de la puesta del sol.

## Cámara

El ESP32 le pide una foto a la Foscam por la red de casa (`snapPicture2`, puerto 88) solo cuando tocás **Ver foto ahora**, y la sube a Firebase. La cámara nunca queda expuesta a internet. El router de Starlink no permite reservar IPs: si la foto deja de andar, mirar la IP nueva en la app de Foscam y cambiarla en Ajustes > Cámara.

## Pines del ESP32 (firmware completo)

| Función | Pin |
|---|---|
| L298N ENA / IN1 / IN2 | 25 / 26 / 27 |
| VL53L0X SDA / SCL / XSHUT | 21 / 22 / 4 |
| Bidón XKC-Y25 (salida amarilla por divisor 27k arriba, 10k a GND) | 35 |
| Bebedero, tornillo 1 | 32 |
| Bebedero, tornillo 2 (más 100k a GND) | 33 |
| Batería B+ por divisor 100k / 100k a GND | 34 |
| Reloj DS3231 SDA / SCL (mismos cables que el láser) · VCC a 3V3 | 21 / 22 |
| Pulsador manual (la otra pata a GND): abre, cierra o para | 13 |
