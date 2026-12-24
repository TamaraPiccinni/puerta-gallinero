# Pares con reducción, misma distancia entre ejes (48 mm = m1.5 x (z1+z2)/2, z1+z2 = 64)
import math, sys
from manifold3d import Manifold
from piezas import gear_profile, cyl, box, save
FACE=8
def aligerar(m, z):
    rr = 1.5*z/2 - 1.25*1.5   # radio de pie
    if rr < 20: return m
    r=(11+rr)/2; rad=min(4,(rr-11)/2-1.5)
    for i in range(6):
        a=math.radians(60*i+30); m=m-cyl(rad,FACE+1,-0.5).translate([r*math.cos(a),r*math.sin(a),0])
    return m
def motor(z):
    g,_=gear_profile(1.5,z,backlash=0.25)
    m=aligerar(g.extrude(FACE),z)+cyl(8,7,FACE)
    d=4.1; flat=3.75
    m=m-(cyl(d/2,40,-1,48)-box(-5,5,d/2-(d-flat),5,-2,50))
    return m-Manifold.cylinder(10,1.25,1.25,24).rotate([-90,0,0]).translate([0,0,FACE+3.5])
def varilla(z):
    g,_=gear_profile(1.5,z,backlash=0.25)
    m=aligerar(g.extrude(FACE),z)+cyl(11,7,FACE)
    m=m-cyl(6.55,30,-1,64)
    return m-Manifold.cylinder(15,1.25,1.25,24).rotate([-90,0,0]).translate([0,0,FACE+3.5])
for zm,zv in [(20,44),(16,48)]:
    save(motor(zm),f"v4_engranaje_motor_{zm}d_m1.5"); save(varilla(zv),f"v4_engranaje_varilla_{zv}d_m1.5")
