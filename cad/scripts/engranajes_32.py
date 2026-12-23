# Par 32:32 m1.5 (relación 1:1, misma distancia entre ejes de 48 mm que el 48:16)
import math
from manifold3d import Manifold
from piezas import gear_profile, cyl, box, save
FACE=8
def aligerar(m, r=16.5, rad=3.5):
    for i in range(6):
        a=math.radians(60*i+30); m=m-cyl(rad,FACE+1,-0.5).translate([r*math.cos(a),r*math.sin(a),0])
    return m
g,_=gear_profile(1.5,32,backlash=0.25)
# motor: eje en D 4.1 / plano 3.75, cubo con prisionero M3
mg=aligerar(g.extrude(FACE))+cyl(8,7,FACE)
d=4.1; flat=3.75
mg=mg-(cyl(d/2,40,-1,48)-box(-5,5,d/2-(d-flat),5,-2,50))
mg=mg-Manifold.cylinder(10,1.25,1.25,24).rotate([-90,0,0]).translate([0,0,FACE+3.5])
# varilla: agujero 13.1, cubo con prisionero M3
rg=aligerar(g.extrude(FACE))+cyl(11,7,FACE)
rg=rg-cyl(6.55,30,-1,64)
rg=rg-Manifold.cylinder(15,1.25,1.25,24).rotate([-90,0,0]).translate([0,0,FACE+3.5])
save(mg,"v3_engranaje_motor_32d_m1.5"); save(rg,"v3_engranaje_varilla_32d_m1.5")
