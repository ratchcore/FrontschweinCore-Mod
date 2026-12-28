"""python3 pause.py: makes assets/pause.jpg, the empty pause menu, out of the frame of assets/menu.jpg."""
import os
from PIL import Image, ImageFilter
A = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets')
m = Image.open(os.path.join(A, 'menu.jpg')).convert('RGB')
W, H, HEAD, FOOT, LEFT = 1100, 998, 172, 48, 560
BODY = H - HEAD - FOOT
sw, sh = m.size
# header: the words are covered with a clean part of it
clean = m.crop((700, 84, 900, 160))
m.paste(m.crop((700, 120, 1000, 162)), (162, 120)); m.paste(clean.resize((126, 34)), (1448, 104))
# without the middle and the line above the bottom: rows of the pink lines at the sides, then columns
body = m.crop((0, HEAD, sw, HEAD + 976)); cut = 976 - BODY
tall = Image.new('RGB', (sw, H))
tall.paste(m.crop((0, 0, sw, HEAD)), (0, 0))
tall.paste(body.crop((0, 0, sw, 400)), (0, HEAD)); tall.paste(body.crop((0, 394 + cut, sw, 970)), (0, HEAD + 400))
tall.paste(m.crop((0, sh - FOOT, sw, sh)), (0, H - FOOT))
out = Image.new('RGB', (W, H))
out.paste(tall.crop((0, 0, LEFT, H)), (0, 0)); out.paste(tall.crop((sw - (W - LEFT), 0, sw, H)), (LEFT, 0))
dark = m.crop((300, 178, 1000, 198)).resize((1, 1), Image.BOX).getpixel((0, 0))
out.paste(dark, (58, HEAD + 3, W - 58, H - FOOT + 4))
out.save(os.path.join(A, 'pause.jpg'), quality=93)
