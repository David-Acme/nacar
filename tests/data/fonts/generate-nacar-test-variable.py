#!/usr/bin/env python3
import hashlib
import pathlib
import sys

from fontTools import varLib
from fontTools.designspaceLib import (
    AxisDescriptor,
    DesignSpaceDocument,
    InstanceDescriptor,
    SourceDescriptor,
)
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools.ttLib.tables._g_l_y_f import GlyphCoordinates

HERE = pathlib.Path(__file__).resolve().parent
BASE = HERE / "nacar-test-sans.ttf"
OUT = HERE / "nacar-test-variable.ttf"
FAMILY = "Nacar Test Variable"
AXIS = "Weight"
ITALIC = "Italic"
SLANT = "Slant"
NEUTRAL = {ITALIC: 0, SLANT: 0}
AXES = (
    ("wght", AXIS, 400, 400, 900),
    ("ital", ITALIC, 0, 0, 1),
    ("slnt", SLANT, -90, 0, 90),
)
EMBOLDEN_UNITS = 60
ADVANCE_GROWTH = 2 * EMBOLDEN_UNITS
FIXED_TIME = 3786825600
INSTANCES = (("Regular", 400), ("Bold", 700), ("Black", 900))


def load_master(embolden):
    font = TTFont(BASE, recalcTimestamp=False)
    glyf = font["glyf"]
    hmtx = font["hmtx"]
    for name in font.getGlyphOrder():
        glyph = glyf[name]
        glyph.removeHinting()
        if glyph.isComposite() or glyph.numberOfContours <= 0:
            if embolden:
                hmtx[name] = (hmtx[name][0] + ADVANCE_GROWTH, hmtx[name][1])
            continue
        if embolden:
            points = list(glyph.coordinates)
            moved = offset_contours(points, glyph.endPtsOfContours, embolden)
            glyph.coordinates = GlyphCoordinates(moved)
            glyph.recalcBounds(glyf)
            hmtx[name] = (hmtx[name][0] + ADVANCE_GROWTH, glyph.xMin)
    for table in ("fpgm", "prep", "cvt "):
        if table in font:
            del font[table]
    os2 = font["OS/2"]
    os2.version = 2
    os2.usDefaultChar = 0
    os2.usBreakChar = 32
    os2.usMaxContext = 0
    os2.sxHeight = glyf["x"].yMax
    os2.sCapHeight = glyf["H"].yMax
    return font


def offset_contours(points, ends, distance):
    moved = list(points)
    start = 0
    for end in ends:
        contour = points[start : end + 1]
        count = len(contour)
        area = sum(
            contour[i][0] * contour[(i + 1) % count][1]
            - contour[(i + 1) % count][0] * contour[i][1]
            for i in range(count)
        )
        for i in range(count):
            normals = []
            for a, b in (
                (contour[(i - 1) % count], contour[i]),
                (contour[i], contour[(i + 1) % count]),
            ):
                dx, dy = b[0] - a[0], b[1] - a[1]
                length = (dx * dx + dy * dy) ** 0.5 or 1.0
                normals.append(
                    (dy / length, -dx / length) if area > 0 else (-dy / length, dx / length)
                )
            sx, sy = normals[0][0] + normals[1][0], normals[0][1] + normals[1][1]
            length = (sx * sx + sy * sy) ** 0.5 or 1.0
            ux, uy = sx / length, sy / length
            cosine = max(0.5, ux * normals[0][0] + uy * normals[0][1])
            scale = distance / cosine
            moved[start + i] = (
                round(contour[i][0] + ux * scale),
                round(contour[i][1] + uy * scale),
            )
        start = end + 1
    return moved


def rename(font, style):
    names = font["name"]
    full = f"{FAMILY} {style}"
    postscript = f"NacarTestVariable-{style}"
    for name_id, value in ((1, FAMILY), (2, style), (3, postscript), (4, full), (6, postscript)):
        names.setName(value, name_id, 3, 1, 0x409)
        names.setName(value, name_id, 1, 0, 0)


def build():
    regular = load_master(False)
    black = load_master(True)
    rename(regular, "Regular")
    rename(black, "Black")

    document = DesignSpaceDocument()
    for tag, name, minimum, default, maximum in AXES:
        axis = AxisDescriptor()
        axis.tag = tag
        axis.name = name
        axis.minimum = minimum
        axis.default = default
        axis.maximum = maximum
        document.addAxis(axis)
    document.addSourceDescriptor(
        name="regular", location={AXIS: 400, **NEUTRAL}, font=regular, familyName=FAMILY, styleName="Regular"
    )
    document.addSourceDescriptor(
        name="black", location={AXIS: 900, **NEUTRAL}, font=black, familyName=FAMILY, styleName="Black"
    )
    for style, weight in INSTANCES:
        document.addInstanceDescriptor(
            familyName=FAMILY,
            styleName=style,
            location={AXIS: weight, **NEUTRAL},
            postScriptFontName=f"NacarTestVariable-{style}",
        )

    variable, _, _ = varLib.build(document)
    variable["head"].created = FIXED_TIME
    variable["head"].modified = FIXED_TIME
    variable.save(OUT)


def check():
    font = TTFont(OUT, recalcTimestamp=False)
    axes = font["fvar"].axes
    assert [(a.axisTag, a.minValue, a.defaultValue, a.maxValue) for a in axes] == [
        ("wght", 400, 400, 900),
        ("ital", 0, 0, 1),
        ("slnt", -90, 0, 90),
    ], [(a.axisTag, a.minValue, a.defaultValue, a.maxValue) for a in axes]
    names = [font["name"].getDebugName(i.subfamilyNameID) for i in font["fvar"].instances]
    assert names == [style for style, _ in INSTANCES], names
    base = TTFont(BASE)
    assert font["hmtx"]["A"][0] == base["hmtx"]["A"][0]
    black = instantiateVariableFont(TTFont(OUT, recalcTimestamp=False), {"wght": 900})
    assert black["hmtx"]["A"][0] == base["hmtx"]["A"][0] + ADVANCE_GROWTH, black["hmtx"]["A"]
    print(OUT.name, hashlib.sha256(OUT.read_bytes()).hexdigest(), OUT.stat().st_size, "bytes")


if __name__ == "__main__":
    build()
    check()
    sys.exit(0)
