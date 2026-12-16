"""Every tutorial text as one spreadsheet, and back into the game.
  export                  tables + translations -> Docs/TutorialText/TutorialText.xlsx
  import <file.xlsx>      English -> the three data tables, Chinese -> ManualTranslations.json + compiled language files
  import <file> --check   only list what would change
Close the editor first. Run with the engine's own Python (this machine has no other):
  "G:/Epic/UE_5.3/Engine/Binaries/ThirdParty/Python3/Win64/python.exe" Scripts/TutorialText/tutorial_text.py export
Only yellow cells that differ from what was exported are written. A text changed in the editor since the export, to
something else than the sheet says, stops the import instead of being overwritten.
"""
import sys, os, json, re, subprocess, tempfile, zipfile
import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
UE = "G:/Epic/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
PROJECT = os.path.join(ROOT, "Vertigo.uproject")
CATALOG = os.path.join(ROOT, "Localization", "ManualTranslations.json")
SHEET = os.path.join(ROOT, "Docs", "TutorialText", "TutorialText.xlsx")
CULTURE = "zh-Hans"
WORK = os.path.join(tempfile.gettempdir(), "VTGTutorialText")

ORDER = ["Attack", "Punch", "Kick", "Dodge", "Charge", "Hammer", "ArmorStance", "AuxPump", "Guard", "EarlyEnding",
         "LeashOrRaw", "AuxPumpLeashed", "AuxPumpRaw"]
TRIGGER = {"None": "手动（对白或 BPLM 调用）", "FirstLeakage": "第一次漏电", "FirstLeakageLeashed": "序章之后，Leashed 第一次漏电",
           "FirstLeakageRaw": "序章之后，Raw 第一次漏电", "FirstLeakagePrologue": "序章里第一次漏电", "FirstPerfectDodge": "第一次完美闪避",
           "FirstCombat": "第一次进战斗", "FirstWeaponPickup": "第一次拿到武器", "FirstArmoredEnemy": "第一次遇到带壳敌人",
           "FirstEnemyAppears": "第一次有敌人出现", "FirstEnemyGuard": "第一次有敌人格挡"}
KEYS = {"IA_Fire": "攻击键（鼠标左键）", "IA_AttackRight": "踢键（鼠标右键）", "IA_Dodge": "闪避键（空格）", "IA_SwitchWeapon": "换武器键（E）"}


# ---------------------------------------------------------------- Unreal
def unreal_run(args, env=None):
    log = os.path.join(WORK, "unreal.log")
    with open(log, "wb") as f:
        code = subprocess.call([UE, PROJECT] + args + ["-unattended", "-nosplash", "-nopause"], stdout=f, stderr=f,
                               env=dict(os.environ, **(env or {})))
    return code, open(log, encoding="utf-8", errors="replace").read()


def tables(changes=None):
    os.makedirs(WORK, exist_ok=True)
    out, given = os.path.join(WORK, "out.json"), os.path.join(WORK, "in.json")
    if os.path.exists(out):
        os.remove(out)
    if changes:
        json.dump(changes, open(given, "w", encoding="utf-8"), ensure_ascii=False)
    unreal_run(["-run=pythonscript", "-script=" + os.path.join(HERE, "ue_tables.py").replace("\\", "/"), "-EnablePlugins=PythonScriptPlugin"],
               {"VTG_TT_MODE": "apply" if changes else "dump", "VTG_TT_OUT": out, "VTG_TT_IN": given})
    if not os.path.exists(out):
        sys.exit("FAILED: Unreal wrote nothing, see " + os.path.join(WORK, "unreal.log"))
    data = json.load(open(out, encoding="utf-8"))
    if "error" in data:
        sys.exit("FAILED inside Unreal:\n" + data["error"])
    return {t: {r["Name"]: r for r in rows} for t, rows in data.items()}


# ---------------------------------------------------------------- FText as the tables print it
LOC = re.compile(r'^NSLOCTEXT\("((?:[^"\\]|\\.)*)", "((?:[^"\\]|\\.)*)", "((?:[^"\\]|\\.)*)"\)$', re.S)


def unescape(s):
    return re.sub(r"\\(.)", lambda m: {"n": "\n", "r": "", "t": "\t"}.get(m.group(1), m.group(1)), s, flags=re.S)


def quote(s):
    return s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")


def split_text(value):
    """(namespace, key, text), or None for an empty field."""
    if not value:
        return None
    m = LOC.match(value)
    if not m:
        sys.exit("FAILED: a text without a localization key: " + value)
    return unescape(m.group(1)), unescape(m.group(2)), unescape(m.group(3))


# A namespace like "[50FB...]" is the asset's own; the catalog files such an entry without it.
def translation_entry(catalog, ns, key):
    found = [e for e in catalog if e["key"] == key and e["namespace"] in (ns, re.sub(r"\s*\[[0-9A-F]{32}\]$", "", ns))]
    return found[0] if found else None


# ---------------------------------------------------------------- what the sheet lists
def collect(data):
    """[(tutorial row or page name, heading, [(id, place, page, key, ns, loc key, English)])] in the order the player meets them."""
    tut, pages, lines = data["DT_Tutorials"], data["DT_InfoPages"], data["DT_InfoPageLines"]
    groups = []

    def entry(table, row, col, place, page, key, value):
        t = split_text(value)
        return [("%s|%s|%s" % (table, row, col), place, page, key) + t] if t else []

    def page_rows(name, label):
        p, rows = pages[name], []
        rows += entry("DT_InfoPages", name, "Breadcrumb", "左上小字（面包屑）", label, "", p["Breadcrumb"])
        rows += entry("DT_InfoPages", name, "Title", "标题", label, "", p["Title"])
        rows += entry("DT_InfoPages", name, "Body", "正文", label, "", p["Body"])
        for n, l in sorted((x for x in lines.items() if x[1]["Page"] == name), key=lambda x: int(x[1]["Order"])):
            rows += entry("DT_InfoPageLines", n, "Label", "按键说明", label, key_name(l["Action"], l["KeyOverride"]), l["Label"])
        rows += entry("DT_InfoPages", name, "DismissLabel", "按钮", label, "", p["DismissLabel"])
        return rows

    for name in [n for n in ORDER if n in tut] + [n for n in tut if n not in ORDER]:
        r = tut[name]
        if r["Style"] == "Hint":
            rows = entry("DT_Tutorials", name, "HintText", "提示文字", "", key_name(r["HintAction"], r["HintKeyOverride"]), r["HintText"])
        else:
            used, rows = [r["CardPage"]] + r["MorePages"], []
            for i, p in enumerate(used):
                rows += page_rows(p, "%d / %d" % (i + 1, len(used)))
        groups.append((name, "%s   ·   %s   ·   %s" % (name, form(r), when(r)), rows))
    if "Combat" in pages:
        groups.append(("Combat", "Combat   ·   查阅页（不会自己弹）", page_rows("Combat", "1 / 1")))
    return groups


def key_name(action, override):
    short = action.split(".")[-1]
    return KEYS.get(short, short if short != "None" else ("" if override == "None" else override))


def form(r):
    n = 1 + len(r["MorePages"])
    return "小提示（不暂停）" if r["Style"] == "Hint" else "大卡片（暂停），" + ("翻页，共 %d 页" % n if n > 1 else "1 页")


def when(r):
    return "%s 关掉以后" % r["After"] if r["AutoTrigger"] == "AfterTutorial" else TRIGGER.get(r["AutoTrigger"], r["AutoTrigger"])


# ---------------------------------------------------------------- xlsx, by hand: there is no openpyxl here
S = {"plain": 0, "head": 1, "group": 2, "info": 3, "edit": 4, "id": 5, "title": 6, "example": 7, "editnum": 8}
STYLES = """<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
<fonts count="6"><font><sz val="11"/><name val="Microsoft YaHei"/></font><font><b/><sz val="11"/><color rgb="FFFFFFFF"/><name val="Microsoft YaHei"/></font>
<font><b/><sz val="12"/><name val="Microsoft YaHei"/></font><font><sz val="9"/><color rgb="FF999999"/><name val="Microsoft YaHei"/></font>
<font><b/><sz val="16"/><name val="Microsoft YaHei"/></font><font><sz val="10"/><color rgb="FF595959"/><name val="Microsoft YaHei"/></font></fonts>
<fills count="5"><fill><patternFill patternType="none"/></fill><fill><patternFill patternType="gray125"/></fill>
<fill><patternFill patternType="solid"><fgColor rgb="FF333F50"/></patternFill></fill><fill><patternFill patternType="solid"><fgColor rgb="FFD9E1F2"/></patternFill></fill>
<fill><patternFill patternType="solid"><fgColor rgb="FFFFF9DB"/></patternFill></fill></fills>
<borders count="2"><border><left/><right/><top/><bottom/><diagonal/></border><border><left style="thin"><color rgb="FFD0D0D0"/></left><right style="thin"><color rgb="FFD0D0D0"/></right><top style="thin"><color rgb="FFD0D0D0"/></top><bottom style="thin"><color rgb="FFD0D0D0"/></bottom><diagonal/></border></borders>
<cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs>
<cellXfs count="9">%s</cellXfs>
</styleSheet>""" % "".join('<xf numFmtId="%d" fontId="%d" fillId="%d" borderId="%d" xfId="0" applyNumberFormat="1" applyFont="1" applyFill="1" applyBorder="1" applyAlignment="1"><alignment vertical="%s" wrapText="%d"/></xf>' % x for x in [
    (0, 0, 0, 0, "top", 1), (0, 1, 2, 1, "center", 1), (0, 2, 3, 0, "center", 0), (0, 5, 0, 1, "top", 1), (49, 0, 4, 1, "top", 1),
    (0, 3, 0, 1, "top", 0), (0, 4, 0, 0, "center", 0), (49, 5, 0, 1, "top", 1), (0, 0, 4, 1, "top", 1)])


def col(i):
    return chr(65 + i)


def width_of(text):
    return sum(2 if ord(c) > 0x2E7F else 1 for c in text)


def sheet_xml(rows, widths, freeze=0, hidden=()):
    """rows: [[(value, style), ...]]; None skips a cell."""
    x = ['<?xml version="1.0" encoding="UTF-8" standalone="yes"?><worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetViews><sheetView workbookViewId="0" showGridLines="0">']
    if freeze:
        x.append('<pane ySplit="%d" topLeftCell="A%d" activePane="bottomLeft" state="frozen"/>' % (freeze, freeze + 1))
    x.append('</sheetView></sheetViews><cols>')
    for i, w in enumerate(widths):
        x.append('<col min="%d" max="%d" width="%s" customWidth="1"%s/>' % (i + 1, i + 1, w, ' hidden="1"' if i in hidden else ""))
    x.append("</cols><sheetData>")
    for n, row in enumerate(rows, 1):
        tall = 1
        for i, c in enumerate(row):
            if c and isinstance(c[0], str) and c[1] not in ("group", "title", "id") and i not in hidden:
                tall = max(tall, sum(1 + int(width_of(l) * 1.08 / widths[i]) for l in c[0].split("\n")))
        height = 30 if row and row[0] and row[0][1] in ("title", "group") else 8 + 17 * tall
        x.append('<row r="%d" ht="%d" customHeight="1">' % (n, height))
        for i, c in enumerate(row):
            if not c:
                continue
            ref = "%s%d" % (col(i), n)
            if isinstance(c[0], (int, float)):
                x.append('<c r="%s" s="%d"><v>%s</v></c>' % (ref, S[c[1]], c[0]))
            elif c[0] == "":
                x.append('<c r="%s" s="%d"/>' % (ref, S[c[1]]))
            else:
                x.append('<c r="%s" s="%d" t="inlineStr"><is><t xml:space="preserve">%s</t></is></c>' % (ref, S[c[1]], escape(c[0])))
        x.append("</row>")
    x.append('</sheetData><pageMargins left="0.4" right="0.4" top="0.5" bottom="0.5" header="0.3" footer="0.3"/><pageSetup orientation="landscape" fitToHeight="0"/></worksheet>')
    return "".join(x)


def write_xlsx(path, sheets):
    R = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
    P = "http://schemas.openxmlformats.org/package/2006/"
    head = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", head + '<Types xmlns="%scontent-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/><Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>' % P
                   + "".join('<Override PartName="/xl/worksheets/sheet%d.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>' % (i + 1) for i in range(len(sheets))) + "</Types>")
        z.writestr("_rels/.rels", head + '<Relationships xmlns="%srelationships"><Relationship Id="rId1" Type="%s/officeDocument" Target="xl/workbook.xml"/></Relationships>' % (P, R))
        z.writestr("xl/workbook.xml", head + '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" xmlns:r="%s"><sheets>' % R
                   + "".join('<sheet name="%s" sheetId="%d" r:id="rId%d"/>' % (escape(s[0]), i + 1, i + 1) for i, s in enumerate(sheets)) + "</sheets></workbook>")
        z.writestr("xl/_rels/workbook.xml.rels", head + '<Relationships xmlns="%srelationships">' % P
                   + "".join('<Relationship Id="rId%d" Type="%s/worksheet" Target="worksheets/sheet%d.xml"/>' % (i + 1, R, i + 1) for i in range(len(sheets)))
                   + '<Relationship Id="rId99" Type="%s/styles" Target="styles.xml"/></Relationships>' % R)
        z.writestr("xl/styles.xml", STYLES)
        for i, s in enumerate(sheets):
            z.writestr("xl/worksheets/sheet%d.xml" % (i + 1), s[1])


def read_xlsx(path):
    """{sheet name: [{column letter: text}]}, from a file saved by Excel, WPS, Google Sheets or this script."""
    local = lambda e: e.tag.split("}")[-1]

    def text(node):  # a run's text, without the phonetic guides Excel may add to Chinese
        out = []
        for c in node:
            if local(c) == "t":
                out.append(c.text or "")
            elif local(c) == "r":
                out += [t.text or "" for t in c if local(t) == "t"]
        return re.sub(r"_x000D_", "", "".join(out)).replace("\r\n", "\n").replace("\r", "\n")

    with zipfile.ZipFile(path) as z:
        shared = [text(si) for si in ET.fromstring(z.read("xl/sharedStrings.xml"))] if "xl/sharedStrings.xml" in z.namelist() else []
        rels = {r.get("Id"): r.get("Target") for r in ET.fromstring(z.read("xl/_rels/workbook.xml.rels"))}
        book, out = ET.fromstring(z.read("xl/workbook.xml")), {}
        for s in (e for e in book.iter() if local(e) == "sheet"):
            target = rels[next(v for k, v in s.attrib.items() if k.endswith("}id"))]
            rows = []
            for row in (e for e in ET.fromstring(z.read(target.lstrip("/") if target.startswith("/") else "xl/" + target)).iter() if local(e) == "row"):
                cells = {}
                for c in row:
                    kind, v = c.get("t"), next((e for e in c if local(e) == "v"), None)
                    inline = next((e for e in c if local(e) == "is"), None)
                    value = text(inline) if inline is not None else "" if v is None or v.text is None else shared[int(v.text)] if kind == "s" else v.text
                    cells[re.match(r"[A-Z]+", c.get("r")).group()] = value
                rows.append(cells)
            out[s.get("name")] = rows
        return out


# ---------------------------------------------------------------- export
TEXT_HEAD = ["第几页", "位置", "配的按键", "English（改这里）", "中文（写这里）", "备注（随便写）", "编号（别改）", "导出时的英文", "导出时的中文"]
SET_HEAD = ["教程", "形式", "什么时候弹", "延迟（秒）", "显示几秒", "进教程菜单", "想怎么改（写给 Claude）", "编号（别改）", "导出时的延迟", "导出时的秒数"]


def export():
    data, catalog = tables(), json.load(open(CATALOG, encoding="utf-8"))["entries"]
    text, count = [[(h, "head") for h in TEXT_HEAD]], 0
    for _, heading, rows in collect(data):
        text.append([(heading, "group")] + [("", "group")] * 6)
        for ident, place, page, key, ns, lkey, english in rows:
            e = translation_entry(catalog, ns, lkey)
            t = (e or {}).get("translations", {}).get(CULTURE, {})
            chinese = t.get("text", "") if t.get("reviewedSource") == english else ""
            stale = "" if chinese or not t.get("text") else "旧译文（英文已变）：" + t["text"]
            text.append([(page, "info"), (place, "info"), (key, "info"), (english, "edit"), (chinese, "edit"), (stale, "edit"), (ident, "id"), (english, "id"), (chinese, "id")])
            count += 1
    settings = [[(h, "head") for h in SET_HEAD]]
    tut = data["DT_Tutorials"]
    for name in [n for n in ORDER if n in tut] + [n for n in tut if n not in ORDER]:
        r, hint = tut[name], tut[name]["Style"] == "Hint"
        delay, secs = float(r["Delay"]), float(r["HintSeconds"])
        settings.append([(name, "info"), (form(r), "info"), (when(r), "info"), (delay, "editnum"), (secs, "editnum") if hint else ("—", "info"),
                         ("" if hint else "是" if r["bInManual"] == "True" else "否", "info"), ("", "edit"), (name, "id"), (delay, "id"), (secs if hint else "", "id")])
    guide = [[("教程文本", "title")], [],
             [("黄色格子可以改，其他别动。改完存成 .xlsx 发回来，我会导回游戏。", "plain")], [],
             [("1. 「文本」页：English 改原文，中文直接写译文。中文空着 = 游戏里先显示英文。", "plain")],
             [("2. 换行：在格子里按 Alt+Enter，游戏里就会换行。", "plain")],
             [("3. 按键图标是游戏自己画的，文字里不用写「按左键」。", "plain")],
             [("4. 小提示尽量两行以内：英文约 100 个字母，中文约 50 个字。", "plain")],
             [("5. 「设置」页：延迟和显示秒数可以直接改。想改形式、翻页、弹出时机，或者加减教程，写在「想怎么改」里，这一列我看了再动手，不会自动导入。", "plain")],
             [("6. 别删「编号」列，导回时靠它对位置。行可以排序。", "plain")], [],
             [("例子（只是示范，不会导入）", "group")],
             [("English：Dodge just before a hit lands for a perfect dodge. It restores health.\n中文：在快被打中的瞬间闪避，就是完美闪避，会回血。", "example")]]
    os.makedirs(os.path.dirname(SHEET), exist_ok=True)
    write_xlsx(SHEET, [("说明", sheet_xml(guide, [100])),
                       ("文本", sheet_xml(text, [9, 19, 20, 62, 50, 26, 16, 10, 10], 1, (7, 8))),
                       ("设置", sheet_xml(settings, [18, 28, 32, 12, 11, 12, 46, 16, 10, 10], 1, (8, 9)))])
    print("EXPORT OK: %d texts, %d tutorials -> %s" % (count, len(settings) - 1, SHEET))


# ---------------------------------------------------------------- import
def do_import(path, check):
    book, data = read_xlsx(path), tables()
    current = {r[0]: r for _, _, rows in collect(data) for r in rows}
    catalog = json.load(open(CATALOG, encoding="utf-8"))["entries"]
    changes, chinese, problems, seen = {}, [], [], set()

    def put(table, row, column, value):
        changes.setdefault(table, {}).setdefault(row, {})[column] = value

    for cells in book["文本"][1:]:
        ident = cells.get("G", "").strip()
        if not ident:
            continue
        if ident in seen or ident not in current:
            problems.append("%s: %s" % (ident, "listed twice" if ident in seen else "no such text in the game any more"))
            continue
        seen.add(ident)
        _, _, _, _, ns, key, now = current[ident]
        english, was = cells.get("D", "").strip(), cells.get("H", "").strip()
        if english != was and english != now.strip():
            if now.strip() != was:
                problems.append("%s: the game's text was changed after the export.\n    game : %r\n    sheet: %r" % (ident, now, english))
                continue
            if not english:
                problems.append("%s: the English is empty; a text cannot be removed from here" % ident)
                continue
            table, row, column = ident.split("|")
            put(table, row, column, 'NSLOCTEXT("%s", "%s", "%s")' % (quote(ns), quote(key), quote(english)))
            print("EN %s\n    - %r\n    + %r" % (ident, now, english))
            now = english
        zh, zh_was = cells.get("E", "").strip(), cells.get("I", "").strip()
        e = translation_entry(catalog, ns, key)
        have = (e or {}).get("translations", {}).get(CULTURE, {})
        # Reworded English drops its old translation, so an unchanged Chinese cell has to be written again too.
        if zh and (have.get("text") != zh or have.get("reviewedSource") != now):
            if zh == zh_was and have.get("text") not in (None, "", zh):
                problems.append("%s: the Chinese was changed in the editor after the export" % ident)
                continue
            marks = lambda s: sorted(re.findall(r"\{[^{}]*\}|<[^<>]*>", s))
            if marks(zh) != marks(now):
                problems.append("%s: {...} or <...> marks differ between English and Chinese" % ident)
                continue
            chinese.append({"namespace": re.sub(r"\s*\[[0-9A-F]{32}\]$", "", ns), "key": key, "source": now, "culture": CULTURE, "text": zh})
            print("ZH %s\n    + %r" % (ident, zh))
        elif zh_was and not zh:
            problems.append("%s: the Chinese was emptied; remove a translation in the editor's panel instead" % ident)
    for ident in current:
        if ident not in seen:
            problems.append("%s: missing from the sheet" % ident)
    for cells in book["设置"][1:]:
        name = cells.get("H", "").strip()
        if not name:
            continue
        for letter, old, column, label in (("D", "I", "Delay", "延迟"), ("E", "J", "HintSeconds", "显示秒数")):
            new, was = cells.get(letter, "").strip(), cells.get(old, "").strip()
            if not was:
                continue
            try:
                value = float(new)
            except ValueError:
                problems.append("%s %s: not a number: %r" % (name, label, new))
                continue
            if abs(value - float(was)) > 1e-6 and abs(value - float(data["DT_Tutorials"][name][column])) > 1e-6:
                if value < (1 if column == "HintSeconds" else 0):
                    problems.append("%s %s: too small: %s" % (name, label, value))
                    continue
                put("DT_Tutorials", name, column, "%f" % value)
                print("SET %s %s: %s -> %s" % (name, label, was, new))
        if cells.get("G", "").strip():
            print("REQUEST (do by hand) %s: %s" % (name, cells["G"].strip()))
    for cells in book["文本"][1:]:
        if cells.get("G", "").strip() and cells.get("F", "").strip():
            print("NOTE %s: %s" % (cells["G"], cells["F"].strip()))
    if problems:
        sys.exit("STOPPED, nothing written:\n  " + "\n  ".join(problems))
    print("%d table cells, %d Chinese texts" % (sum(len(c) for t in changes.values() for c in t.values()), len(chinese)))
    if check or not (changes or chinese):
        print("CHECK ONLY, nothing written" if check else "Nothing to import")
        return
    if changes:
        after = tables(changes)
        for table, rows in changes.items():
            for row, cells in rows.items():
                for column, value in cells.items():
                    got = after[table][row][column]
                    same = abs(float(got) - float(value)) < 1e-4 if column in ("Delay", "HintSeconds") else split_text(got) == split_text(value)
                    if not same:
                        sys.exit("FAILED: %s %s %s reads back as %r" % (table, row, column, got))
    # Also with no Chinese: the catalog has to hear about reworded English.
    given = os.path.join(WORK, "chinese.json")
    json.dump(chinese, open(given, "w", encoding="utf-8"), ensure_ascii=False)
    code, log = unreal_run(["-run=VTGLocalization", "-GatherPath=/Game/Widget/InfoPage", "-ReviewedImport=" + given.replace("\\", "/")])
    if code or "REVIEWED TRANSLATIONS IMPORT PASS" not in log:
        errors = [l for l in log.splitlines() if "LogTemp: Error" in l]
        sys.exit("FAILED in the translation step (the English is already in the tables):\n" + "\n".join(errors[-5:]))
    catalog = json.load(open(CATALOG, encoding="utf-8"))["entries"]
    for c in chinese:
        e = translation_entry(catalog, c["namespace"], c["key"])
        if not e or e["translations"].get(CULTURE) != {"text": c["text"], "reviewedSource": c["source"]}:
            sys.exit("FAILED: %s did not reach the translation table" % c["key"])
    print("IMPORT OK")


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    if sys.argv[1:] == ["export"]:
        export()
    elif len(sys.argv) >= 3 and sys.argv[1] == "import":
        do_import(sys.argv[2], "--check" in sys.argv)
    else:
        sys.exit(__doc__)
