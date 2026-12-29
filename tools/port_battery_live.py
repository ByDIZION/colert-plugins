#!/usr/bin/env python3
"""Переводит мод Windhawk battery-live.wh.cpp в плагин Colert.

    python tools/port_battery_live.py путь/к/battery-live.wh.cpp 1.0.0
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
END = "// Windhawk: runs the app above in a dedicated windhawk.exe process"

HEADER = '''\
/*colert
id = "battery-live"
name = "Battery Live"
version = "{version}"
kind = "plugin"
summary = "Заряд беспроводных мышей, клавиатур, наушников и геймпадов на панели задач"
author = "krisgfx9, dizion"
license = "GPL-3.0-or-later"
homepage = "https://github.com/ByDIZION/colert-plugins/blob/main/battery-live/main.cpp"
tags = ["батарея", "аккумулятор", "заряд", "мышь", "наушники", "геймпад", "клавиатура", "battery", "mouse", "headset", "gamepad", "keyboard"]
libs = [{libs}]
description = """
Показывает заряд беспроводных устройств прямо на панели задач или значками в трее. Поддерживает Logitech, Razer, SteelSeries, Corsair, HyperX, PlayStation, Xbox, Steam Controller, Bluetooth и другие устройства.

Есть окно со всеми устройствами, история заряда, уведомления, панель «Сейчас играет», громкость приложений и горячие клавиши. Настройки открываются правым щелчком по виджету.

Не работает одновременно с программой BatteryHub и с модом Battery Live для Windhawk: сначала закройте или выключите их.

Основан на программе Wireless Device Battery Monitor, автор krisgfx9 (github.com/krisgfx9/Wireless-Device-Battery-Monitor). Перенос и изменения: dizion.
"""
*/
'''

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
out = ROOT / "battery-live" / "main.cpp"
out.write_text(HEADER.format(version=sys.argv[2], libs=", ".join(f'"{lib}"' for lib in libs)) + code + FOOTER, encoding="utf-8", newline="\n")
print(out, len(code.splitlines()), "строк")
