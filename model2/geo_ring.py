# geo_ring.py IN OUT: the engine's geo.cpp, with one addition: a display list whose jumps lead in a circle ends there.
# (A jump has no way back and the list does not change while it is read, so a second jump to one place would repeat for ever;
# the board goes round until the next picture starts. Daytona leaves such a list now and then, e.g. picture 55,613 of the long run.)
import sys
s = open(sys.argv[1]).read()
for a, b in ((" bool end_code = false;\n\n\t// reset raster frame variables", " bool end_code = false;\n\tuint32_t been[0x20000 / 4 / 32] = {};\n\n\t// reset raster frame variables"),
             ("			address = (opcode & 0x1ffff) / 4;\n\n			/* update our pointer */", "			address = (opcode & 0x1ffff) / 4;\n			if (been[address >> 5] >> (address & 31) & 1) break;\n			been[address >> 5] |= 1u << (address & 31);\n\n			/* update our pointer */")):
    a, b = a.replace(" bool end", "\tbool end", 1), b.replace(" bool end", "\tbool end", 1)
    assert s.count(a) == 1, a
    s = s.replace(a, b)
# ... and a second one: a picture's list of polygons can be lent to another processor (rt::geo_lent: its first one's address); the next picture is then written into a second list instead of over it
a = "\tpolys.clear();\n"
assert s.count(a) == 1
s = s.replace(a, "\tif (rt::geo_lent && polys.data() == rt::geo_lent) { static std::vector<GeoPoly> *spare = new std::vector<GeoPoly>; spare->reserve(2400); std::swap(polys, *spare); }\n" + a)
k = s.index("namespace rt {") + len("namespace rt {")
s = s[:k] + "\nconst void *geo_lent = nullptr;\n" + s[k:]
open(sys.argv[2], 'w').write(s)
