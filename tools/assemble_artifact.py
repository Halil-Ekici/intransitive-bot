"""Assemble web/ into web_artifact/ following the Artifact page contract:
no doctype/html/head/body wrappers, title + inline CSS at the top, inline app.js; worker + wasm stay as files."""
import os
import re
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "web")
DST = os.path.join(ROOT, "web_artifact")
os.makedirs(DST, exist_ok=True)

html = open(os.path.join(SRC, "index.html"), encoding="utf-8").read()
css = open(os.path.join(SRC, "style.css"), encoding="utf-8-sig").read()
js = open(os.path.join(SRC, "app.js"), encoding="utf-8-sig").read()

body = html[html.index("<body>") + len("<body>"): html.index("</body>")]
body = body.replace('<script src="app.js"></script>', "")
# single dark look: make the platform form controls and scrollbars follow it
css = css.replace(":root {", ":root {\n  color-scheme: dark;", 1)

page = (
    "<title>Intransitive Arena</title>\n"
    "<style>\n" + css + "\n</style>\n"
    + body.strip() + "\n"
    "<script>\n" + js + "\n</script>\n"
)
open(os.path.join(DST, "index.html"), "w", encoding="utf-8").write(page)
for f in ("engine-worker.js", "rps.wasm"):
    shutil.copyfile(os.path.join(SRC, f), os.path.join(DST, f))
print("assembled", len(page), "bytes;", os.listdir(DST))
