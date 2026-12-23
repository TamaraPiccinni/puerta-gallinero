import math
from manifold3d import Manifold
from piezas import cyl, box, save
H=55      # alto del travesaño (parámetro)
T=5       # espesor placa vertical
S=8       # espesor estante
AX=29.8   # eje varilla desde la cara del travesaño (12,5 + 17,3)
MX=-48    # eje del motor (lado opuesto al láser)
LX=39     # láser sobre el ala de la tapa del carro
x0,x1=MX-27,LX+14
# placa vertical (se atornilla a la cara del travesaño); estante arriba hacia afuera
plate=box(x0,x1,-T,0,-H,0)
shelf=box(x0,x1,-T,AX+22,-S,0)
m=plate+shelf
# nervios
for x in (x0,x1-6,-14):
    rib=Manifold.extrude if False else None
    m=m+Manifold.hull(box(x,x+6,0,0.1,-H,-S)+box(x,x+6,0,AX+10,-S-0.1,-S))
# buje de la varilla (agujero 13,2) + rebaje para arandela de 30
m=m+cyl(12,6,0).translate([0,AX,0])
m=m-cyl(6.6,40,-20,64).translate([0,AX,0])
m=m-cyl(15.6,2.2,4,64).translate([0,AX,0])
# motor colgado: boss central + 4 M3 a 29,4 mm
m=m-cyl(7,30,-20,48).translate([MX,AX,0])
for dx in (-14.7,14.7):
    for dy in (-14.7,14.7):
        m=m-cyl(1.7,30,-20,24).translate([MX+dx,AX+dy,0])
# ventana del láser (VL53L0X mirando hacia abajo) + 2 ranuras para precinto
m=m-box(LX-6,LX+6,AX-6,AX+6,-30,10)
for dx in (-10,10):
    m=m-box(LX+dx-1.5,LX+dx+1.5,AX-8,AX+8,-30,10) if False else m
# agujeros de tornillos a la madera (Ø4,5 avellanados)
for x in (x0+8,(x0+x1)/2-20,x1-8):
    for z in (-H*0.35,-H*0.75):
        h=Manifold.cylinder(T+2,2.3,2.3,24).rotate([90,0,0]).translate([x,1,z])
        c=Manifold.cylinder(2.6,2.3,4.6,24).rotate([90,0,0]).translate([x,0.01,z])
        m=m-h-c
save(m.rotate([90,0,0]),"soporte_superior_motor_varilla_laser")
