"""Create paired-angle review sheets from local Blender preview renders."""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def sheets(root):
    rows = json.loads((root / "inventory.json").read_text(encoding="utf-8"))
    font = ImageFont.truetype("arial.ttf", 18)
    for faction in sorted({row["faction"] for row in rows if row["id"]}):
        fighters = sorted((r for r in rows if r["faction"] == faction), key=lambda r: r["id"])
        sheet = Image.new("RGB", (1380, ((len(fighters) + 2) // 3) * 250), "#171a20")
        draw = ImageDraw.Draw(sheet)
        for i, row in enumerate(fighters):
            x, y = (i % 3) * 460, (i // 3) * 250
            draw.text((x + 12, y + 8), f"{row['id']}  {row['name']}", fill="#e8e6e0", font=font)
            for offset, angle in enumerate(("front", "back")):
                with Image.open(root / "Previews" / f"{row['id']}-{angle}.png") as preview:
                    preview.thumbnail((218, 210))
                    sheet.paste(preview, (x + 12 + offset * 222, y + 34))
        sheet.save(root / f"{faction}-contact-sheet.jpg", quality=92)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    sheets(parser.parse_args().root)
