from manifold3d import Manifold
from piezas import box, cyl, hexagon, save
PT=9.75; L=20; TIP=1.25; W=18
DROP=PT-TIP; RUN=DROP/0.5774      # 30°
def half(nut):
    core=box(0,W,-L/2,L/2,0,PT)
    hi=box(0,W,L/2+RUN-0.3,L/2+RUN,PT-TIP,PT)
    lo=box(0,W,-L/2-RUN,-L/2-RUN+0.3,PT-TIP,PT)
    s=Manifold.batch_hull([core,hi])+Manifold.batch_hull([core,lo])
    for y in (-6,6):
        s=s-cyl(2.15,20,-1,24).translate([9,y,0])
        s=s-(hexagon(6.6,7.6,-0.01) if nut else cyl(4.9,4.0,-0.01,40)).translate([9,y,0])
    return s.rotate([180,0,0])
save(half(False),"patin_mitad_A_cabeza_x6"); save(half(True),"patin_mitad_B_tuerca_x6")
print(round(RUN,1))
