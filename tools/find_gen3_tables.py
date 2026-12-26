#!/usr/bin/env python3
"""Busca en una ROM GBA de 3.ª generación las tablas de gráficos y paletas de
personajes, para escribir la entrada de un juego en client/games/catalog.json.

Solo lee la ROM local; no la copia ni la modifica.
Uso: python3 tools/find_gen3_tables.py <rom.gba>
"""
import struct
import sys

BASE = 0x08000000


def main(path):
    with open(path, "rb") as handle:
        rom = handle.read()
    u16 = lambda o: struct.unpack_from("<H", rom, o)[0]
    u32 = lambda o: struct.unpack_from("<I", rom, o)[0]
    is_pointer = lambda v: BASE <= v < BASE + len(rom)

    def is_graphics_info(pointer):
        if not is_pointer(pointer) or pointer - BASE > len(rom) - 0x24:
            return False
        o = pointer - BASE
        sides = (8, 16, 32, 48, 64, 88, 96, 128)
        return (u16(o + 8) in sides and u16(o + 10) in sides and u16(o + 6) <= 0x2000
                and is_pointer(u32(o + 0x18)) and is_pointer(u32(o + 0x1C)))

    def run(start, step, valid):
        count = 0
        while start + step * count + step <= len(rom) and valid(start + step * count):
            count += 1
        return count

    print("Tablas de gráficos (sprites.gfxTable):")
    offset = 0
    while offset < len(rom) - 4:
        count = run(offset, 4, lambda o: is_graphics_info(u32(o)))
        if count >= 60:
            print(f"  0x{BASE + offset:08X}  {count} entradas")
        offset += 4 * max(count, 1)

    print("Tablas de paletas (sprites.paletteTable):")
    offset = 0
    while offset < len(rom) - 8:
        count = run(offset, 8, lambda o: is_pointer(u32(o)) and u16(o + 4) >> 8 == 0x11 and u16(o + 6) == 0)
        if count >= 8:
            print(f"  0x{BASE + offset:08X}  {count} paletas")
        offset += 8 * count if count else 4


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
