# tgp_any.py IN OUT: the engine's m2_tgp_board.cpp without its check for the one geometry program it was made for: whatever the game uploads goes to the translator (tgp_jit.cpp)
import re, sys
s = open(sys.argv[1]).read()
s, n = re.subn(r'(?m)^( *)if \(upload_\.size\(\) != tgpgen::program_words .*$', r'\1tgpgen::program_loaded(tgp_); if (upload_.size() > 0x1000)', s); assert n == 1
s, n = re.subn(r'(?m)^namespace rt \{', 'namespace rt::tgpgen { void program_loaded(Tgp &); }\nnamespace rt {', s, count=1); assert n == 1
open(sys.argv[2], 'w').write(s)
