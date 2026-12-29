#!/usr/bin/env python3
"""Обновляет Battery Live из версии для Windhawk. Паспорт остаётся прежним, меняются версия, библиотеки и код.

    python tools/port_battery_live.py путь/к/battery-live.wh.cpp 1.0.4 "Что нового"
"""
import pathlib
import re
import subprocess
import sys
from datetime import date

ROOT = pathlib.Path(__file__).resolve().parent.parent
END = "// Windhawk: runs the app above in a dedicated windhawk.exe process"

FOOTER = """
// ---------------------------------------------------------------------------------------------
// Colert: запуск и остановка
// ---------------------------------------------------------------------------------------------

BOOL ColertStart() {
    return WhTool_ModInit();
}

void ColertStop() {
    WhTool_ModUninit();
}

// Кнопка «Настроить» в Colert.
extern "C" __declspec(dllexport) void ColertOpen() {
    DWORD pid = 0;
    HWND w = FindWindowW(L"WirelessBatteryWnd", nullptr);
    if (w && GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId()) PostMessageW(w, WM_COLERT_OPEN, 0, 0);
}
"""

text = pathlib.Path(sys.argv[1]).read_text(encoding="utf-8-sig")
options = re.search(r"^// @compilerOptions\s+(.+)$", text, re.M).group(1)
libs = [o.removeprefix("-l") for o in options.split() if o not in ("-lruntimeobject", "-luuid")]
libs += ["api-ms-win-core-winrt-l1-1-0", "api-ms-win-core-winrt-string-l1-1-0"]  # вместо runtimeobject
body = text.split("// ==/WindhawkModReadme==")[1]
app, glue = body.split(END)
app = app.rstrip().rsplit("\n", 1)[0]
glue = glue.split("// Windhawk tool mod implementation for mods")[0]
glue = glue.split("\n", 2)[2]  # остаток рамки
glue = glue.replace("прежняя версия мода", "мод Battery Live для Windhawk")
glue = glue.replace("Windhawk starts it again with the mod or at sign-in.", "Colert starts it again on request or at sign-in.")
code = (app + "\n\n" + glue.rstrip() + "\n").replace("Wh_Log(", "ColertLog(").replace("\r\n", "\n")
assert not re.search(r"\bWh_[A-Z]", code), "остались вызовы Windhawk"
out = ROOT / "plugins" / "battery-live" / "main.cpp"
version, news = sys.argv[2], sys.argv[3]
header = re.match(r"/\*colert.*?\*/\n", out.read_text(encoding="utf-8"), re.S)[0]
names = ", ".join(f'"{lib}"' for lib in libs)
header = re.sub(r'^version = .*$', f'version = "{version}"', header, count=1, flags=re.M)
header = re.sub(r"^libs = .*$", lambda _: f"libs = [{names}]", header, count=1, flags=re.M)
header = header.replace('changes = """\n', f'changes = """\n{version} ({date.today():%d.%m.%Y})\n- {news}\n\n', 1)
out.write_text(header + code + FOOTER, encoding="utf-8", newline="\n")
# Свои доработки: общая кнопка для многих устройств, время рядом с процентами.
subprocess.run(["git", "apply", "tools/battery-live.patch"], cwd=ROOT, check=True)
print(out, len(code.splitlines()), "строк")
