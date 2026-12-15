"""Every T("...") / TF("...") string in src/ has a row in Strings.cpp's
table, and every row has all four languages (run by run-host-tests.sh)."""
import pathlib
import re
import sys

SRC = pathlib.Path(__file__).resolve().parent.parent / "src"
LITERAL = r'"(?:[^"\\]|\\.)*"'
# T( or TF( followed by one or more adjacent string literals.
CALL = re.compile(r'\bTF?\(\s*((?:' + LITERAL + r'\s*)+)')
ROW = re.compile(r'\{\s*((?:' + LITERAL + r'\s*,?\s*)+)\}', re.S)


def join(literals):
    return "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', literals))


table_text = (SRC / "Strings.cpp").read_text()
start = table_text.index("kTranslations[]")
table_text = table_text[start:table_text.index("\n};", start)]
table = {}
bad = 0
for row in ROW.finditer(table_text):
    cells = re.findall(r'((?:' + LITERAL + r'\s*)+),?', row.group(1))
    cells = [join(c) for c in cells]
    if len(cells) != 4:
        print("row without four languages: %r" % cells[:1])
        bad += 1
        continue
    if cells[0] in table:
        print("row twice: %r" % cells[0])
        bad += 1
    table[cells[0]] = cells

used = set()
for path in sorted(SRC.glob("*.cpp")):
    source = path.read_text().replace("B_UTF8_ELLIPSIS", '"\\xE2\\x80\\xA6"')
    for call in CALL.finditer(source):
        used.add((join(call.group(1)), path.name))

for text, name in sorted(used):
    if text not in table:
        print("%s: no translation for %r" % (name, text))
        bad += 1
for english, cells in table.items():
    marks = sorted(set(re.findall(r"%[1-3]", english)))
    for cell in cells[1:]:
        if sorted(set(re.findall(r"%[1-3]", cell))) != marks:
            print("placeholders differ: %r / %r" % (english, cell))
            bad += 1

print("%d strings used, %d rows, %d problems" % (len(used), len(table), bad))
sys.exit(1 if bad else 0)
