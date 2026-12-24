#!/usr/bin/env python3
"""Embed presets/factory.txt as a C++ string. Usage: embed_presets.py IN.txt OUT.h"""
import sys
text = open(sys.argv[1], encoding="ascii").read()
assert ')PRG"' not in text
open(sys.argv[2], "w").write("// Generated from presets/factory.txt by tools/embed_presets.py. Edit that file, not this one.\n#pragma once\n"
                              'static const char kFactoryPresets[] = R"PRG(' + text + ')PRG";\n')
