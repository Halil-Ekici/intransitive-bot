"""Bake a single paste-into-console file: py -3 tools/bake_console.py build/x.wasm site_bot_konsol.js"""
import base64
import gzip
import sys

wasm, out = sys.argv[1], sys.argv[2]
s = base64.b64encode(gzip.compress(open(wasm, "rb").read(), 9)).decode()
js = open("tools/site_bot.js", encoding="utf-8-sig").read().replace("'__WASM_B64__'", "'" + s + "'")
header = (
    "// Intransitive botu - sitenin 'Play the Engine' sayfasinda konsola yapistir.\n"
    "// 20 oyun oynar (Hard), renkleri sirayla degistirir; skor sag ustte ve konsolda [BOT] satirlarinda.\n"
)
open(out, "w", encoding="utf-8").write(header + js + "\n")
print(len(header + js), "bytes ->", out)
