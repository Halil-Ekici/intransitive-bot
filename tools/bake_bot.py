"""Bake tools/site_bot.js with a gzipped base64 wasm: py -3 tools/bake_bot.py build/x.wasm build/site_bot_x.js"""
import base64
import gzip
import sys

wasm, out = sys.argv[1], sys.argv[2]
s = base64.b64encode(gzip.compress(open(wasm, "rb").read(), 9)).decode()
js = open("tools/site_bot.js", encoding="utf-8-sig").read().replace("__WASM_B64__", s)
js += "\n'started'\n"
open(out, "w", encoding="utf8").write(js)
print(len(js), "non-ascii:", sorted(set(c for c in js if ord(c) > 127)))
