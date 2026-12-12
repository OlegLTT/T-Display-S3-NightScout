"""Derive a native 12 px LVGL font from the bundled uncompressed 16 px font."""
from pathlib import Path
import re
from PIL import Image

root = Path(__file__).resolve().parents[1]
source = (root / 'src/fonts/corporate_s_w10_16.c').read_text(encoding='utf-8')
bitmap = re.search(r'(static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap\[\] = \{)(.*?)(\n\};)', source, re.S)
raw = re.sub(r'/\*.*?\*/', '', bitmap[2], flags=re.S)
data = bytes(int(x, 16) for x in re.findall(r'0x[0-9a-fA-F]+', raw))
table = re.search(r'(static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc\[\] = \{)(.*?)(\n\};)', source, re.S)
records = re.findall(r'\{\.bitmap_index = (\d+), \.adv_w = (\d+), \.box_w = (\d+), \.box_h = (\d+), \.ofs_x = (-?\d+), \.ofs_y = (-?\d+)\}', table[2])
assert len(records) > 100 and len(records) == table[2].count('.bitmap_index')
packed, glyphs = bytearray(), []
for record in records:
    index, advance, width, height, x, y = map(int, record)
    new_index = len(packed)
    new_width, new_height = round(width * .75), round(height * .75)
    if width and height:
        new_width, new_height = max(1, new_width), max(1, new_height)
        pixels = [((data[index + i // 2] >> (0 if i % 2 else 4)) & 15) * 17 for i in range(width * height)]
        image = Image.new('L', (width, height)); image.putdata(pixels)
        small = image.resize((new_width, new_height), Image.Resampling.BOX)
        levels = [round(pixel / 17) for pixel in small.getdata()]
        if len(levels) % 2: levels.append(0)
        packed.extend((levels[i] << 4) | levels[i + 1] for i in range(0, len(levels), 2))
    glyphs.append('    {.bitmap_index = %d, .adv_w = %d, .box_w = %d, .box_h = %d, .ofs_x = %d, .ofs_y = %d},' %
                  (new_index, round(advance * .75), new_width, new_height, round(x * .75), round(y * .75)))
new_bitmap = '\n' + '\n'.join('    ' + ', '.join(f'0x{value:02x}' for value in packed[i:i + 16]) + ',' for i in range(0, len(packed), 16))
source = source[:table.start(2)] + '\n' + '\n'.join(glyphs) + source[table.end(2):]
source = source[:bitmap.start(2)] + new_bitmap + source[bitmap.end(2):]
source = source.replace('corporate_s_w10_16', 'corporate_s_w10_12').replace('CORPORATE_S_W10_16', 'CORPORATE_S_W10_12')
source = source.replace('.line_height = 18,', '.line_height = 14,').replace('.base_line = 3,', '.base_line = 2,')
source = '/* Native 12 px derivative of corporate_s_w10_16.c. Regenerate: python scripts/generate_small_font.py */\n' + source
(root / 'src/fonts/corporate_s_w10_12.c').write_text(source, encoding='utf-8')
print('Generated 12 px font:', len(records), 'glyphs,', len(packed), 'bitmap bytes')
