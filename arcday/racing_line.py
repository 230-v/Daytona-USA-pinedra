# racing_line.py FILE: our copy of the engine's geo.cpp (geo_ring.py), with one addition: all matrices of a picture are kept, with the lens set at that time (racing_line.h finds the camera among them)
import sys
s = open(sys.argv[1]).read()
for i in ("i", "i+9"):
    a = "\t\tgeo->matrix[%s] = u2f(*input++);\n\n\treturn input;" % i
    assert s.count(a) == 1
    s = s.replace(a, a.replace("\treturn input;", "\t{ GeoCamera c; for (int k = 0; k < 12; k++) c.m[k] = geo->matrix[k]; c.fx = geo->focus.x, c.fy = geo->focus.y; if (geo_cameras_n < 512) geo_cameras[geo_cameras_n++] = c; }\n\treturn input;"))
k = s.index("namespace rt {") + len("namespace rt {")
s = s[:k] + "\nstruct GeoCamera { float m[12], fx, fy; }; GeoCamera geo_cameras[512]; int geo_cameras_n = 0;      // (plain room: nothing of it in a save state)\n" + s[k:]
open(sys.argv[1], 'w').write(s)
