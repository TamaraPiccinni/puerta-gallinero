import math
from manifold3d import Manifold
from piezas import gear_profile, cyl, box, save
FACE=8
# motor: 48T m1.5, eje en D
g,_=gear_profile(1.5,48,backlash=0.25)
mg=g.extrude(FACE)+cyl(8,7,FACE)
for i in range(6):
    a=math.radians(60*i); mg=mg-cyl(7,FACE+1,-0.5).translate([21*math.cos(a),21*math.sin(a),0])
d=4.1; flat=3.75
mg=mg-(cyl(d/2,40,-1,48)-box(-5,5,d/2-(d-flat),5,-2,50))
mg=mg-Manifold.cylinder(10,1.25,1.25,24).rotate([-90,0,0]).translate([0,0,FACE+3.5])
# varilla: 16T m1.5, agujero 13 mm, prisionero M3 radial
g2,_=gear_profile(1.5,16,backlash=0.25)
rg=g2.extrude(FACE)-cyl(6.55,20,-1,64)
rg=rg-Manifold.cylinder(15,1.25,1.25,24).rotate([-90,0,0]).translate([0,0,FACE/2])
save(mg,"v2_engranaje_motor_48d_m1.5"); save(rg,"v2_engranaje_varilla_16d_m1.5")
