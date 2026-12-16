#!/usr/bin/env python3
# SPDX-License-Identifier: CeCILL-2.1
"""Cut the drawings out of the figures of the README, for a phone screen.

The mobile application shows the drawing alone: the titles and the explanations are written
in QML, where they are translated and stay readable. Run again when a figure changes.
"""

import re
import xml.etree.ElementTree as ET
from pathlib import Path

SVG = "http://www.w3.org/2000/svg"
ET.register_namespace("", SVG)

FOLDER = Path(__file__).resolve().parent

# Output name: (source figure, x, y, width, height) of the part to keep.
PARTS = {
    "lists": ("level_set_lists", 28, 92, 464, 350),
    "switch_1": ("level_set_switch", 29, 139, 258, 186),
    "switch_2": ("level_set_switch", 339, 139, 258, 186),
    "switch_3": ("level_set_switch", 649, 139, 258, 186),
    "chan_vese": ("chan_vese_speed", 28, 108, 432, 318),
    "chan_vese_means": ("chan_vese_speed", 486, 264, 310, 56),
    "majority_vote": ("majority_vote", 28, 100, 516, 296),
}


def anchor(element):
    """A point that tells where an element of the figures is."""
    def number(name):
        return float(element.get(name, 0))

    tag = element.tag.split("}")[1]
    if tag == "rect":
        return number("x") + number("width") / 2, number("y") + number("height") / 2
    if tag == "circle":
        return number("cx"), number("cy")
    if tag == "line":
        return (number("x1") + number("x2")) / 2, (number("y1") + number("y2")) / 2
    if tag == "path":
        values = re.findall(r"-?\d+(?:\.\d+)?", element.get("d"))
        return float(values[0]), float(values[1])
    return number("x"), number("y")


for name, (source, x, y, width, height) in PARTS.items():
    figure = ET.parse(FOLDER.parent / f"{source}.svg").getroot()
    part = ET.Element(f"{{{SVG}}}svg", {
        "viewBox": f"{x} {y} {width} {height}",
        "width": str(width),
        "height": str(height),
        "font-family": figure.get("font-family"),
    })
    ET.SubElement(part, f"{{{SVG}}}rect", {
        "x": str(x), "y": str(y), "width": str(width), "height": str(height), "fill": "#ffffff",
    })
    for element in figure:
        if element.tag == f"{{{SVG}}}defs":
            part.append(element)
            continue
        # The frame of the whole figure is not part of the drawing.
        if float(element.get("width", 0)) > width:
            continue
        ax, ay = anchor(element)
        if x <= ax <= x + width and y <= ay <= y + height:
            part.append(element)
    ET.ElementTree(part).write(FOLDER / f"{name}.svg", encoding="utf-8")
