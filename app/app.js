import { initializeApp } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-app.js";
import { getAuth, GoogleAuthProvider, signInWithPopup, signInWithRedirect, onAuthStateChanged, signOut }
  from "https://www.gstatic.com/firebasejs/10.12.2/firebase-auth.js";
import { getDatabase, ref, onValue, set, update, query, limitToLast, serverTimestamp }
  from "https://www.gstatic.com/firebasejs/10.12.2/firebase-database.js";
import { firebaseConfig } from "./config.js";

const app = initializeApp(firebaseConfig);
const auth = getAuth(app);
const db = getDatabase(app);
const $ = (id) => document.getElementById(id);

const TEXTO_ESTADO = {
  abierta: "Abierta", cerrada: "Cerrada", subiendo: "Abriendo…", bajando: "Cerrando…",
  detenida: "Detenida", trabada: "Trabada", desconocida: "Sin datos",
};

let estado = {};
let desuscribir = [];

// ---------- Sesión ----------
$("entrar").onclick = async () => {
  const proveedor = new GoogleAuthProvider();
  try { await signInWithPopup(auth, proveedor); }
  catch { await signInWithRedirect(auth, proveedor); }
};
$("salir").onclick = () => signOut(auth);
$("copiarUid").onclick = () => navigator.clipboard.writeText($("uid").textContent);

onAuthStateChanged(auth, (usuario) => {
  desuscribir.forEach((f) => f());
  desuscribir = [];
  $("salir").hidden = !usuario;
  $("login").hidden = !!usuario;
  $("panel").hidden = true;
  $("sinPermiso").hidden = true;
  if (!usuario) { ponerConexion("Sin sesión", ""); return; }
  escuchar(usuario);
});

function sinPermiso(usuario) {
  $("panel").hidden = true;
  $("sinPermiso").hidden = false;
  $("uid").textContent = usuario.uid;
  ponerConexion("Sin permiso", "mal");
}

function escuchar(usuario) {
  const error = () => sinPermiso(usuario);
  desuscribir.push(onValue(ref(db, "estado"), (s) => {
    $("panel").hidden = false;
    estado = s.val() || {};
    pintarEstado();
  }, error));
  desuscribir.push(onValue(ref(db, "config"), (s) => llenarConfig(s.val() || {}), () => {}));
  desuscribir.push(onValue(ref(db, "foto"), (s) => pintarFoto(s.val()), () => {}));
  desuscribir.push(onValue(query(ref(db, "historial"), limitToLast(30)), (s) => pintarHistorial(s.val()), () => {}));
}

// ---------- Estado ----------
function ponerConexion(texto, clase) {
  const el = $("conexion");
  el.textContent = texto;
  el.className = "conexion " + clase;
}

function hace(ms) {
  if (!ms) return "nunca";
  const seg = Math.max(0, Math.round((Date.now() - ms) / 1000));
  if (seg < 60) return "recién";
  const min = Math.round(seg / 60);
  if (min < 60) return `hace ${min} min`;
  const h = Math.round(min / 60);
  if (h < 48) return `hace ${h} h`;
  return new Date(ms).toLocaleDateString("es-AR");
}

function chip(el, valor) {
  const textos = { ok: "Con agua", bajo: "Bajo", seco: "Seco", "sin sensor": "Sin sensor" };
  el.textContent = textos[valor] || "—";
  el.className = "chip " + (valor === "ok" ? "ok" : valor === "bajo" || valor === "seco" ? "mal" : "");
}

function pintarEstado() {
  const e = estado;
  const nombre = e.puerta || "desconocida";
  $("estadoPuerta").textContent = TEXTO_ESTADO[nombre] || nombre;
  $("estadoPuerta").className = "estado " + nombre;
  $("posicion").textContent = e.posicion >= 0 ? `Abierta al ${e.posicion} %${e.usaLaser === false ? " (estimado)" : ""}` : "Posición sin calibrar";
  const abierto = e.posicion >= 0 ? e.posicion : nombre === "abierta" ? 100 : 0;
  $("hoja").setAttribute("transform", `translate(0 ${-1.15 * abierto})`);

  const aviso = $("aviso");
  aviso.hidden = true;
  if (nombre === "trabada") { aviso.textContent = "Se cortó el motor por seguridad. Revisá la puerta y después tocá Abrir o Cerrar."; aviso.hidden = false; }
  else if (e.reintentoPendiente) { aviso.textContent = "Algo frenó la puerta al cerrar. Va a reintentar en un minuto."; aviso.hidden = false; }

  chip($("bidon"), e.bidon);
  chip($("bebedero"), e.bebedero);
  $("abre").textContent = e.abre || "—";
  $("cierra").textContent = e.cierra || "—";
  $("modo").textContent = e.automatico === false ? "Manual" : e.modoHorario === "fijo" ? "Horas fijas" : "Según el sol";
  $("reloj").textContent = e.reloj || "—";
  $("modo").className = "chip " + (e.automatico === false ? "" : "ok");
  $("bateria").textContent = e.bateria > 0 ? `${e.bateria.toFixed(2)} V` : "Sin medir";
  $("wifi").textContent = e.rssi ? `${e.rssi} dBm (${e.rssi > -60 ? "buena" : e.rssi > -75 ? "regular" : "débil"})` : "—";
  $("contacto").textContent = hace(e.ultimoContacto);
  $("version").textContent = e.version || "—";
  $("segApertura").textContent = e.segApertura > 0 ? e.segApertura : "—";
  $("mmActual").textContent = e.mm > 0 ? e.mm : "—";

  // Alertas en la app: se ven al abrirla
  const alertas = [];
  if (nombre === "trabada") alertas.push("La puerta está trabada.");
  if (e.bidon === "bajo") alertas.push("El bidón de agua está bajo.");
  if (e.bebedero === "seco") alertas.push("El bebedero no tiene agua.");
  if (e.bateria > 0 && e.bateria < 3.4) alertas.push("Batería baja: puede haberse cortado la luz.");
  const enLinea = e.ultimoContacto && Date.now() - e.ultimoContacto < 3 * 60 * 1000;
  if (!enLinea) alertas.push("El ESP32 no responde.");
  avisarCambios(alertas);
  $("alertas").hidden = !alertas.length;
  $("alertas").innerHTML = "";
  alertas.forEach((a) => { const p = document.createElement("p"); p.textContent = a; $("alertas").append(p); });
  ponerConexion(enLinea ? "Puerta en línea" : `Sin respuesta del ESP32 (${hace(e.ultimoContacto)})`, enLinea ? "ok" : "mal");
}
// Notificación del sistema mientras la app está abierta o en segundo plano reciente
let alertasPrevias = null;
function avisarCambios(alertas) {
  if (alertasPrevias === null) { alertasPrevias = alertas; return; }
  const nuevas = alertas.filter((a) => !alertasPrevias.includes(a));
  alertasPrevias = alertas;
  if (!nuevas.length || !("Notification" in window)) return;
  if (Notification.permission === "default") Notification.requestPermission();
  if (Notification.permission === "granted")
    navigator.serviceWorker?.ready.then((r) => nuevas.forEach((a) => r.showNotification("Gallinero", { body: a, icon: "icons/icono-192.png" })));
}

setInterval(() => { if (!$("panel").hidden) pintarEstado(); }, 30000);

// ---------- Comandos ----------
document.querySelectorAll("[data-accion]").forEach((b) => {
  b.addEventListener("click", async () => {
    const accion = b.dataset.accion;
    if (accion === "reiniciar" && !confirm("¿Reiniciar el ESP32?")) return;
    if (accion === "forzarCierre" && !confirm("Va a bajar sin frenar aunque haya algo abajo. ¿Seguro?")) return;
    const botones = document.querySelectorAll("[data-accion]");
    botones.forEach((x) => (x.disabled = true));
    const msj = $("enviado");
    try {
      await set(ref(db, "comando"), { accion, t: serverTimestamp() });
      msj.textContent = accion === "foto" ? "Pidiendo la foto…" : "Orden enviada. La puerta la toma en unos segundos.";
    } catch {
      msj.textContent = "No se pudo enviar la orden.";
    }
    msj.hidden = false;
    setTimeout(() => { botones.forEach((x) => (x.disabled = false)); msj.hidden = true; }, 4000);
  });
});

// ---------- Foto ----------
function pintarFoto(f) {
  if (!f || !f.img) return;
  $("foto").src = "data:image/jpeg;base64," + f.img;
  $("foto").hidden = false;
  $("fotoHora").textContent = "Foto " + hace(f.t);
}

// ---------- Historial ----------
function pintarHistorial(datos) {
  const lista = $("historial");
  lista.innerHTML = "";
  const items = Object.values(datos || {}).sort((a, b) => (b.t || 0) - (a.t || 0));
  if (!items.length) { lista.innerHTML = '<li class="suave">Todavía no hay movimientos.</li>'; return; }
  for (const it of items) {
    const li = document.createElement("li");
    const t = document.createElement("time");
    t.textContent = it.t ? new Date(it.t).toLocaleString("es-AR", { weekday: "short", hour: "2-digit", minute: "2-digit", day: "numeric", month: "numeric" }) : "";
    li.append(t, document.createTextNode(it.txt || ""));
    lista.append(li);
  }
}

// ---------- Ajustes ----------
const form = $("formConfig");
const POR_DEFECTO = { automatico: true, margenAbrir: 0, margenCerrar: 30, mmAbierta: 80, mmCerrada: 400,
  invertir: false, usarBidon: false, usarBebedero: false, umbralBebedero: 400, camIp: "192.168.1.170",
  modoHorario: "sol", horaAbrir: "06:00", horaCerrar: "20:00", segundosCerrar: 6, detectarObstaculo: false, cerrarPorTiempo: true, segundosBajada: 0,
  usarLaser: false, segundosAbrir: 63, segundosCerrar2: 59 };

function llenarConfig(c) {
  const v = { ...POR_DEFECTO, ...c };
  for (const [k, val] of Object.entries(v)) {
    const campo = form.elements[k];
    if (!campo || document.activeElement === campo) continue;
    if (campo.type === "checkbox") campo.checked = !!val; else campo.value = val;
  }
}

form.addEventListener("submit", async (ev) => {
  ev.preventDefault();
  const datos = {};
  for (const k of Object.keys(POR_DEFECTO)) {
    const campo = form.elements[k];
    datos[k] = campo.type === "checkbox" ? campo.checked : campo.type === "number" ? Number(campo.value) : campo.value.trim();
  }
  await update(ref(db, "config"), datos);
  $("guardado").hidden = false;
  setTimeout(() => ($("guardado").hidden = true), 4000);
});

document.querySelectorAll("[data-usar]").forEach((b) => {
  b.onclick = () => { if (estado.mm > 0) form.elements[b.dataset.usar].value = estado.mm; };
});

if ("serviceWorker" in navigator) navigator.serviceWorker.register("sw.js");
