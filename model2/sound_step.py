# sound_step.py IN OUT: the engine's game_loop.cpp, with one change: how much time a picture stands for in the sound is a variable (rt::sound_step, seconds).
# So the pictures can come at 60 a second and the music keeps its own speed (the menu's line "rate").
import sys
s = open(sys.argv[1]).read()
a = "    sound_->send(bytes_.data(), bytes_.size());\n    sound_->advance(1.0 / kFrameHz);"
assert s.count(a) == 1
s = s.replace(a, a.replace("1.0 / kFrameHz", "sound_step"))
b = "uint64_t GameLoop::SoundPacket::execute() {"
assert s.count(b) == 1
s = s.replace(b, "double sound_step = 1.0 / GameLoop::kFrameHz;\n" + b)
open(sys.argv[2], 'w').write(s)
