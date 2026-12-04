"""Compile a standalone Forge AArch32 NRO using Zig."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


def pack_nro(elf: bytes) -> bytes:
    if elf[:7] != b"\x7fELF\x01\x01\x01" or struct.unpack_from("<H", elf, 18)[0] != 40:
        raise ValueError("Expected a little-endian ARM ELF32 shared object")
    ph_offset = struct.unpack_from("<I", elf, 28)[0]
    ph_size, count = struct.unpack_from("<HH", elf, 42)
    segments = [struct.unpack_from("<8I", elf, ph_offset + pos * ph_size) for pos in range(count)]
    loads = [seg for seg in segments if seg[0] == 1]
    dynamic, = (seg for seg in segments if seg[0] == 2)
    if [seg[6] for seg in loads] != [4, 5, 6] or loads[0][2] or loads[0][4] < 0xA0:
        raise ValueError("Unexpected ELF load segments")
    data_address = loads[2][2] & ~0xFFF
    text_end = loads[1][2] + loads[1][4]
    if text_end > data_address:
        raise ValueError("ELF code and writable data share an NRO page")
    image_end = loads[2][2] + loads[2][4]
    bss_size = loads[2][5] - loads[2][4]
    image = bytearray(image_end)
    for _, file_offset, address, _, size, *_ in loads:
        image[address:address + size] = elf[file_offset:file_offset + size]
    # Recomp preserves each ELF segment's linked virtual address. Replace the ELF header with NRO0 and MOD0.
    image[:0xA0] = bytes(0xA0)
    struct.pack_into("<I", image, 4, 0x80)
    struct.pack_into("<4s10I", image, 0x10, b"NRO0", 0, image_end, 0, 0, text_end,
                     data_address, 0, data_address, image_end - data_address, bss_size)
    struct.pack_into("<4sIII", image, 0x80, b"MOD0", dynamic[2] - 0x80,
                     image_end - 0x80, image_end + bss_size - 0x80)
    return bytes(image)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zig", default="zig")
    parser.add_argument("--out", required=True, type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--bind-test", action="store_true")
    mode.add_argument("--ground-test", action="store_true")
    options = parser.parse_args()
    source = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory() as temp:
        elf = Path(temp) / "valor_rush.elf"
        subprocess.run([
            options.zig, "cc", "--target=arm-linux-gnueabi", "-mcpu=cortex_a9", "-marm",
            "-mfloat-abi=softfp", "-std=c11", "-Os", "-Wall", "-Wextra", "-Werror", "-fPIC",
            "-ffreestanding", "-fno-builtin", "-fno-stack-protector", "-fno-unwind-tables",
            "-nostdlib", "-shared", "-Wl,--hash-style=sysv,-z,max-page-size=4096,-z,norelro",
            *["-DVALOR_RUSH_BIND_TEST"] * options.bind_test,
            *["-DVALOR_RUSH_GROUND_TEST"] * options.ground_test,
            str(source / "native_entry.c"), str(source / "rush_routes.c"),
            str(source / "rush_timing.c"), str(source / "rush_settings.c"), "-o", str(elf),
        ], check=True)
        payload = pack_nro(elf.read_bytes())
    options.out.parent.mkdir(parents=True, exist_ok=True)
    options.out.write_bytes(payload)
    print(f"{options.out} ({len(payload)} bytes)")


if __name__ == "__main__":
    main()
