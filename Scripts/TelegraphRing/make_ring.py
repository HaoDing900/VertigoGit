# Boss AI Toolkit circle telegraph -> ring that is solid at the edge and fades to nothing at the centre.
#
# Makes T_Telegraph_CircleRing (RGBA, linear; the material reads ALPHA as opacity) and points MI_Telegraph_Circle's BaseTexture and
# PulseTexture at it. M_Telegraph is shared by every telegraph shape and is NOT touched.
# Opacity on screen = (Base + Pulse * 0.75) * Opacity(0.25), so a texel of 1.0 here is the brightest the decal gets.
#
# Your own art: put it at art/T_Telegraph_CircleRing_art.png (brightness = opacity) and it is used instead.
# Do NOT reimport a greyscale PNG onto the texture in the editor: no alpha = a solid red square in game.
#
# Run with the editor closed:
#   UnrealEditor-Cmd.exe Vertigo.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended -nullrhi
# Re-running overwrites the texture; tweak the knobs below and run again.
import os
import struct
import zlib

import unreal

# ---- knobs (radius 0 = centre, 1 = edge of the circle) ----
RIM_WIDTH = 0.06      # solid band at the edge
RIM_VALUE = 1.0       # brightness of that band
FADE_POWER = 2.5      # how fast the inside fades: higher = emptier centre
INSIDE_VALUE = 0.55   # brightness just inside the rim, fading to 0 at the centre
SIZE = 512

ROOT = os.path.dirname(os.path.abspath(__file__))
PNG = os.path.join(ROOT, 'T_Telegraph_CircleRing.png')
# Hand-painted art wins over the generated ring when this file exists. Any 8-bit PNG (grey / RGB / RGBA,
# non-interlaced): its brightness becomes the alpha, black = see-through. The knobs above are then ignored.
ART = os.path.join(ROOT, 'art', 'T_Telegraph_CircleRing_art.png')
TEX_DIR = '/Game/AI/BossAIToolkit/Assets/Decals/Textures'
TEX = TEX_DIR + '/T_Telegraph_CircleRing'
OLD_TEX = TEX_DIR + '/T_Telegraph_Cricle'
MI = '/Game/AI/BossAIToolkit/Assets/Decals/Materials/MI_Telegraph_Circle'


def value_at(r):
    edge = 0.98  # leave a pixel or two of zero so clamped UVs stay empty outside
    aa = 1.5 / (SIZE * 0.5)
    if r >= edge + aa:
        return 0.0
    outer = 1.0 if r <= edge else 1.0 - (r - edge) / aa
    rim_start = edge - RIM_WIDTH
    if r >= rim_start:
        v = RIM_VALUE
    else:
        v = INSIDE_VALUE * (max(r, 0.0) / rim_start) ** FADE_POWER
        # soften the step from the fade into the rim
        blend = max(0.0, 1.0 - (rim_start - r) / aa)
        v = v + (RIM_VALUE - v) * blend
    return max(0.0, min(1.0, v * outer))


def read_png_brightness(path):
    """8-bit non-interlaced PNG -> (width, height, list of rows of 0..255 brightness)."""
    data = open(path, 'rb').read()
    pos, idat, width, height, ctype = 8, b'', 0, 0, 0
    while pos < len(data):
        length, tag = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if tag == b'IHDR':
            width, height, depth, ctype, _, _, interlace = struct.unpack('>IIBBBBB', body)
            if depth != 8 or interlace or ctype not in (0, 2, 4, 6):
                raise RuntimeError('%s: need 8-bit, non-interlaced grey/RGB/RGBA PNG' % path)
        elif tag == b'IDAT':
            idat += body
        pos += 12 + length
    bpp = {0: 1, 2: 3, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(idat)
    stride = width * bpp
    prev = bytearray(stride)
    out = []
    for y in range(height):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = line
        if ctype in (0, 4):
            row = [line[x * bpp] for x in range(width)]
        else:
            row = [max(line[x * bpp], line[x * bpp + 1], line[x * bpp + 2]) for x in range(width)]
        if ctype in (4, 6):  # existing alpha multiplies in
            row = [row[x] * line[x * bpp + bpp - 1] // 255 for x in range(width)]
        out.append(row)
    return width, height, out


def write_png():
    rows = bytearray()
    if os.path.exists(ART):
        width, height, art = read_png_brightness(ART)
        for row in art:
            rows.append(0)
            for v in row:
                rows += bytes((v, v, v, v))  # the material reads alpha: no alpha channel = a solid square
        return finish_png(rows, width, height)
    half = SIZE * 0.5
    for y in range(SIZE):
        rows.append(0)
        for x in range(SIZE):
            r = (((x + 0.5 - half) ** 2 + (y + 0.5 - half) ** 2) ** 0.5) / half
            v = int(round(value_at(r) * 255))
            rows += bytes((v, v, v, v))  # the material reads alpha: no alpha channel = a solid square
    finish_png(rows, SIZE, SIZE)


def finish_png(rows, width, height):
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)

    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(bytes(rows), 9)) + chunk(b'IEND', b'')
    with open(PNG, 'wb') as f:
        f.write(png)


def import_texture():
    task = unreal.AssetImportTask()
    task.filename = PNG
    task.destination_path = TEX_DIR
    task.destination_name = 'T_Telegraph_CircleRing'
    task.replace_existing = True
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(TEX)
    old = unreal.load_asset(OLD_TEX)
    tex.set_editor_property('srgb', False)  # values above are opacity, not colour
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT)
    for prop in ('address_x', 'address_y', 'lod_group', 'mip_gen_settings'):
        tex.set_editor_property(prop, old.get_editor_property(prop))  # set_editor_property runs PostEditChange
    return tex


def main():
    write_png()
    tex = import_texture()
    mi = unreal.load_asset(MI)
    lib = unreal.MaterialEditingLibrary
    for name in ('BaseTexture', 'PulseTexture'):
        lib.set_material_instance_texture_parameter_value(mi, name, tex)
    lib.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_asset(TEX, only_if_is_dirty=False)
    unreal.EditorAssetLibrary.save_asset(MI, only_if_is_dirty=False)
    got = [(p.parameter_info.name, p.parameter_value.get_path_name()) for p in mi.get_editor_property('texture_parameter_values')]
    unreal.log('TELEGRAPHRING %s address=%s %s' % (got, tex.get_editor_property('address_x'), tex.get_editor_property('address_y')))


main()
