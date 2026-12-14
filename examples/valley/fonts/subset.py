"""Optional regeneration with fontTools and the upstream ZenOldMincho-Medium.ttf."""
from pathlib import Path
import sys
from fontTools import subset
from fontTools.ttLib import TTFont

folder = Path(__file__).parent
font = TTFont(sys.argv[1])
chars = (folder / "characters.txt").read_text(encoding="utf-8").strip()
options = subset.Options()
options.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]
options.hinting = False
glyphs = subset.Subsetter(options=options)
glyphs.populate(unicodes=list(range(32, 127)) + [ord(c) for c in chars])
glyphs.subset(font)
for record in font["name"].names:
    if record.nameID in [1, 3, 4, 6]:
        name = "HanagasumiMincho" if record.nameID == 6 else "Hanagasumi Mincho"
        record.string = name.encode(record.getEncoding())
font.save(folder / "HanagasumiMincho.ttf")
