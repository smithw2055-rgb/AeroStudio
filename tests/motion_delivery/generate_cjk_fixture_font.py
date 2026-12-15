"""Regenerate the original, test-only CJK TrueType fixture (requires fontTools)."""
from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

OUT = Path(__file__).resolve().parent / "MotionDeliveryCjk.ttf"


def rectangles(*boxes):
    pen = TTGlyphPen(None)
    for x0, y0, x1, y1 in boxes:
        pen.moveTo((x0, y0))
        pen.lineTo((x0, y1))
        pen.lineTo((x1, y1))
        pen.lineTo((x1, y0))
        pen.closePath()
    return pen.glyph()


def main():
    # Original geometric test glyphs for U+4E2D and U+6587, not for app UI.
    glyphs = {
        ".notdef": rectangles(),
        "uni4E2D": rectangles(
            (80, 280, 170, 720), (770, 280, 860, 720),
            (170, 630, 770, 720), (170, 280, 770, 370),
            (425, 90, 515, 890),
        ),
        "uni6587": rectangles(
            (420, 710, 520, 880), (80, 610, 860, 700),
            (325, 455, 415, 610), (525, 455, 615, 610),
            (410, 335, 530, 455), (275, 210, 435, 335),
            (505, 210, 665, 335), (100, 100, 290, 210),
            (650, 100, 840, 210),
        ),
    }
    font = FontBuilder(1000, isTTF=True)
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap({0x4E2D: "uni4E2D", 0x6587: "uni6587"})
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics({name: (940, glyph.xMin if hasattr(glyph, "xMin") else 0)
                                 for name, glyph in glyphs.items()})
    font.setupHorizontalHeader(ascent=900, descent=-100)
    font.setupNameTable({
        "familyName": "Motion Delivery CJK Fixture",
        "styleName": "Regular",
        "uniqueFontIdentifier": "AeroStudio-MotionDeliveryCjkFixture-Regular",
        "fullName": "Motion Delivery CJK Fixture Regular",
        "psName": "MotionDeliveryCjkFixture-Regular",
        "licenseDescription": "CC0 1.0 Universal; original test-only glyphs",
        "licenseInfoURL": "https://creativecommons.org/publicdomain/zero/1.0/",
    })
    font.setupOS2(sTypoAscender=900, sTypoDescender=-100,
                  usWinAscent=900, usWinDescent=100)
    font.setupPost()
    font.font.recalcTimestamp = False
    font.font["head"].created = font.font["head"].modified = 3786912000
    font.save(OUT)


if __name__ == "__main__":
    main()
