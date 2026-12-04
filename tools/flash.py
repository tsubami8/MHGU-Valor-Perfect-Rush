"""Convert the alpha channels of the four local BC7 effect textures into ImGui spans."""
import struct
from PIL import Image

TEXTURES = {
    "burst": ("tex_0004_cm_04_0051_ALPG.tex.28", (48, 48)),
    "streak": ("tex_0004_cm_04_0063_ALBA.tex.28", (48, 8)),
    "glow": ("tex_0004_cm_04_0004_ALBA.tex.28", (24, 24)),
    "halo": ("tex_0004_cm_05_0052_MSK4.tex.28", (40, 40)),
}


def build(files, headers):
    lines = ["/* Sunbreak provider 150, EFX 120/121 billboard texture coverage. */",
             "typedef struct { unsigned char x, y, end, alpha; } FlashSpan;"]
    for name, (filename, size) in TEXTURES.items():
        data = files[filename].read_bytes()
        width, height = struct.unpack_from("<2H", data, 8)
        kind, = struct.unpack_from("<I", data, 16)
        offset, _, length = struct.unpack_from("<QII", data, 40)
        if data[:4] != b"TEX\0" or kind not in (98, 99) or offset + length > len(data):
            raise ValueError(f"Unexpected texture format: {filename}")
        image = Image.frombytes("RGBA", (width, height), data[offset:offset + length], "bcn", 7)
        alpha = image.getchannel("A").resize(size, Image.Resampling.LANCZOS)
        lines.append(f"static const FlashSpan {name}_spans[] = {{")
        for y in range(alpha.height):
            x = 0
            row = []
            while x < alpha.width:
                start, value = x, round(alpha.getpixel((x, y)) / 17) * 17
                x += 1
                while x < alpha.width and round(alpha.getpixel((x, y)) / 17) * 17 == value:
                    x += 1
                if value:
                    row.append(f"{{{start},{y},{x},{value}}}")
            if row:
                lines.append("    " + ",".join(row) + ",")
        lines.append("};")
    (headers / "rush_flash.h").write_text("\n".join(lines) + "\n", encoding="ascii")
