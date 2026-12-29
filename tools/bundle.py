"""Собирает плагины со стилями: паспорт, общий движок shared/styler.cpp и своя часть shared/<id>.cpp.

    python tools/bundle.py

Паспорт правьте прямо в plugins/<id>/main.cpp, код только в shared.
"""

import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
engine = (ROOT / "shared" / "styler.cpp").read_text(encoding="utf-8")
for own in sorted((ROOT / "shared").glob("*-styler.cpp")):
    out = ROOT / "plugins" / own.stem / "main.cpp"
    header = re.match(r"/\*colert.*?\*/\n", out.read_text(encoding="utf-8"), re.S)[0]
    top, plugin = own.read_text(encoding="utf-8").removeprefix("//@top\n").split("//@plugin\n")
    code = engine.replace("//@top\n", top).replace("//@plugin\n", plugin)
    out.write_text(header + "\n" + code, encoding="utf-8", newline="\n")
    print(out.relative_to(ROOT), len(code.splitlines()), "строк")
