"""Piezas impresas para la puerta del gallinero (husillo 1/2" Whitworth).
Genera STL con manifold3d. Todas las medidas en mm."""
import math, numpy as np
from manifold3d import Manifold, CrossSection
import trimesh

TOL = 0.2

def box(x0, x1, y0, y1, z0, z1):
    return Manifold.cube([x1-x0, y1-y0, z1-z0]).translate([x0, y0, z0])

def cyl(r, h, z0=0, n=64):
    return Manifold.cylinder(h, r, r, n).translate([0, 0, z0])

def hexagon(af, h, z0=0):
    """Prisma hexagonal con caras planas paralelas al eje X (esquinas sobre Y)."""
    r = af / math.sqrt(3)
    pts = [(r*math.cos(math.radians(30+60*i)), r*math.sin(math.radians(30+60*i))) for i in range(6)]
    return CrossSection([pts]).extrude(h).translate([0, 0, z0])

def save(m, name):
    mesh = m.to_mesh()
    t = trimesh.Trimesh(vertices=mesh.vert_properties[:, :3], faces=mesh.tri_verts)
    t.export(f"/home/claude/puerta/stl/{name}.stl")
    b = t.bounds
    print(f"{name}: {np.round(b[1]-b[0],1)} mm, estanco={t.is_watertight}, vol={t.volume/1000:.1f} cm3")
    return t

# ---------------- Engranajes rectos, módulo 2 ----------------
def inv(a):
    return math.tan(a) - a

def gear_profile(m, z, pa=20, backlash=0.3, steps=10):
    pa = math.radians(pa)
    rp = m*z/2; rb = rp*math.cos(pa); ra = rp + m; rf = rp - 1.25*m
    s = math.pi*m/2 - backlash
    half = s/(2*rp)
    r0 = max(rb, rf)
    radii = [r0 + (ra-r0)*i/steps for i in range(steps+1)]
    flank = []
    for r in radii:
        a = math.acos(min(1, rb/r))
        flank.append((r, half + inv(pa) - inv(a)))
    pts = []
    pitch = 2*math.pi/z
    for k in range(z):
        c = k*pitch
        tooth = []
        if rf < rb:
            tooth.append((rf, c - flank[0][1]))
        for r, ph in flank:
            tooth.append((r, c - ph))
        for r, ph in reversed(flank):
            tooth.append((r, c + ph))
        if rf < rb:
            tooth.append((rf, c + flank[0][1]))
        # arco de fondo hasta el próximo diente
        a_end = c + (flank[0][1] if rf >= rb else flank[0][1])
        a_next = c + pitch - flank[0][1]
        for i in range(1, 4):
            tooth.append((rf, a_end + (a_next-a_end)*i/4))
        pts += [(r*math.cos(t), r*math.sin(t)) for r, t in tooth]
    return CrossSection([pts]), ra

FACE = 8  # ancho de diente

# Engranaje del motor: 48 dientes, eje en D (Ø3,9 / plano 3,6)
g, ra = gear_profile(2, 48)
motor_gear = g.extrude(FACE)
hub = cyl(8, 7, FACE)                     # cubo Ø16 x 7 arriba de los dientes
motor_gear = motor_gear + hub
# alivianado: 6 ventanas
for i in range(6):
    a = math.radians(60*i)
    motor_gear = motor_gear - cyl(9, FACE+1, -0.5).translate([28*math.cos(a), 28*math.sin(a), 0])
d_bore = 3.9 + 0.2; flat = 3.6 + 0.15
bore = cyl(d_bore/2, 40, -1, 48) - box(-5, 5, d_bore/2 - (d_bore - flat), 5, -2, 50)
motor_gear = motor_gear - bore
# agujero para prisionero M3 (autorroscante) contra el plano
setscrew = Manifold.cylinder(10, 1.25, 1.25, 24).rotate([-90, 0, 0]).translate([0, 0, FACE+3.5])
motor_gear = motor_gear - setscrew

# Engranaje de la varilla: 16 dientes, alojamiento hexagonal para tuerca 1/2" (19 mm)
g2, ra2 = gear_profile(2, 16)
rod_gear = g2.extrude(FACE) + cyl(15, 4, FACE)   # anillo Ø30 x 4 para que la tuerca entre completa
rod_gear = rod_gear - hexagon(18.7 + 0.4, 30, -1)

# ---------------- Carro con juego (husillo) ----------------
BASE_T = 4            # placa que va remachada a la chapa
BLK = (32, 36, 26)    # bloque de tuercas: ancho X, alto Y, profundidad Z
GAP = 0.6
JUEGO = 25            # juego vertical del bloque
WALL = 5
cav_x = BLK[0] + 2*GAP
cav_z = BLK[2] + GAP
cav_y = BLK[1] + JUEGO
BOT = 5               # tapa inferior integrada
rod_z = BASE_T + GAP/2 + BLK[2]/2   # eje de la varilla respecto de la cara de la chapa

ox = cav_x/2 + WALL
body = box(-35, 35, 0, BOT + cav_y + 2, 0, BASE_T)                       # placa base 70 de ancho
body = body + box(-ox, ox, 0, BOT + cav_y, 0, BASE_T + cav_z + WALL)    # caja
body = body - box(-cav_x/2, cav_x/2, BOT, BOT + cav_y + 1, BASE_T, BASE_T + cav_z)
# agujero de la varilla en la tapa inferior (eje a lo largo de Y)
rod_hole = Manifold.cylinder(BOT + 2, 7.5, 7.5, 48).rotate([-90, 0, 0]).translate([0, -1, rod_z])
body = body - rod_hole
# agujeros para remaches / tornillos M4 en la placa base
for x in (-28, 28):
    for y in (8, BOT + cav_y - 8):
        body = body - cyl(2.1, 20, -1, 24).translate([x, y, 0])
# agujeros guía M3 en la parte superior de las paredes laterales (para la tapa)
for x in (-(cav_x/2 + WALL/2), cav_x/2 + WALL/2):
    body = body - Manifold.cylinder(14, 1.3, 1.3, 24).rotate([90, 0, 0]).translate([x, BOT + cav_y + 1, rod_z])

# tapa superior del carro + blanco para el láser (ala de 35 mm hacia un costado)
cap_t = 5
cap = box(-ox, ox + 35, 0, cap_t, 0, BASE_T + cav_z + WALL)
cap = cap - Manifold.cylinder(cap_t + 2, 7.5, 7.5, 48).rotate([-90, 0, 0]).translate([0, -1, rod_z])
for x in (-(cav_x/2 + WALL/2), cav_x/2 + WALL/2):
    cap = cap - Manifold.cylinder(cap_t + 2, 1.7, 1.7, 24).rotate([-90, 0, 0]).translate([x, -1, rod_z])
    cap = cap - Manifold.cylinder(2, 3.2, 3.2, 24).rotate([-90, 0, 0]).translate([x, cap_t - 1.9, rod_z])
# para imprimir: apoyar la cara grande sobre la cama
cap_print = cap.rotate([90, 0, 0])

# bloque de tuercas (se imprime parado, eje de la varilla vertical)
blk = box(-BLK[0]/2, BLK[0]/2, -BLK[2]/2, BLK[2]/2, 0, BLK[1])
NUT_H = 11.5
blk = blk - hexagon(18.7 + 0.4, NUT_H, -0.01).rotate([0, 0, 0])
blk = blk - hexagon(18.7 + 0.4, NUT_H + 0.02, BLK[1] - NUT_H)
blk = blk - cyl(6.9, BLK[1] + 2, -1, 48)
# el hexágono queda con esquinas sobre Y: rotarlo para que las esquinas vayan sobre X (más ancho)
blk = blk  # esquinas sobre Y=±11,0 dentro de 26 → ok con paredes de 2 mm; girar 90° para usar los 32 mm
blk = box(-BLK[0]/2, BLK[0]/2, -BLK[2]/2, BLK[2]/2, 0, BLK[1])
hx1 = hexagon(18.7 + 0.4, NUT_H, -0.01).rotate([0, 0, 90])
hx2 = hexagon(18.7 + 0.4, NUT_H + 0.02, BLK[1] - NUT_H).rotate([0, 0, 90])
blk = blk - hx1 - hx2 - cyl(6.9, BLK[1] + 2, -1, 48)

# ---------------- Patín (dos mitades) ----------------
PT = 5.1      # espesor de cada mitad
SHEET = 1.0
L_BODY, L_TIP = 30, 10
def patin_half(lip):
    core = box(-3, 15, -L_BODY/2, L_BODY/2, 0, PT)
    tip_hi = box(3, 9, L_BODY/2 + L_TIP - 0.5, L_BODY/2 + L_TIP, 0, 1.5)
    tip_lo = box(3, 9, -L_BODY/2 - L_TIP, -L_BODY/2 - L_TIP + 0.5, 0, 1.5)
    shape = Manifold.batch_hull([core, tip_hi]) + Manifold.batch_hull([core, tip_lo])
    if lip:   # escalón de 1 mm que llena el espesor de la chapa más allá del borde
        shape = shape + box(-3, -0.2, -L_BODY/2, L_BODY/2, PT - 0.01, PT + SHEET)
    for y in (-9, 9):
        shape = shape - cyl(1.75, 20, -1, 24).translate([7, y, 0])
        if lip:
            shape = shape - cyl(3.1, 2.2, -0.01, 32).translate([7, y, 0])      # cabeza del tornillo
        else:
            shape = shape - hexagon(5.6, 2.6, -0.01).translate([7, y, 0])       # tuerca M3
    return shape

if __name__ == "__main__":
    import os
    os.makedirs("/home/claude/puerta/stl", exist_ok=True)
    save(motor_gear, "engranaje_motor_48d")
    save(rod_gear, "engranaje_varilla_16d")
    save(body, "carro_cuerpo")
    save(cap_print, "carro_tapa_con_blanco_laser")
    save(blk, "carro_bloque_tuercas")
    save(patin_half(True), "patin_mitad_A_x4")
    save(patin_half(False), "patin_mitad_B_x4")
    print("eje varilla a", rod_z, "mm de la cara de la chapa; distancia entre ejes de engranajes:", (96+32)/2)
