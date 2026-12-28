"""python3 header.py: writes the two header lines into assets/menu.jpg and menu-en.jpg (run once on pictures with the old
one-line header, then pause.py)."""
import os
from PIL import Image, ImageDraw, ImageFont
A = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets')
bold = lambda s: ImageFont.truetype(os.path.join(A, 'ChakraPetch-Bold.ttf'), s)
for name, word in (('menu.jpg', 'INVENTAR'), ('menu-en.jpg', 'INVENTORY')):
    m = Image.open(os.path.join(A, name)).convert('RGB')
    m.paste(m.crop((700, 82, 1100, 162)), (162, 82))        # the old words, under a clean piece of the header
    d = ImageDraw.Draw(m)
    d.text((168, 101), 'Frontschwein', font=bold(32), fill='#ffffff', anchor='lm')
    d.text((168 + d.textlength('Frontschwein', font=bold(32)), 101), 'Core', font=bold(32), fill='#ff2e88', anchor='lm')
    d.text((167, 138), word, font=bold(42), fill='#f77bb0', anchor='lm')
    m.save(os.path.join(A, name), quality=93)
