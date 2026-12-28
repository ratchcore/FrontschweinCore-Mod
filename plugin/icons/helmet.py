"""python3 helmet.py: makes assets/helmet.png, the helmet of the launcher's banner with soft edges, for the main menu."""
import os
from PIL import Image, ImageDraw, ImageFilter
H = os.path.dirname(os.path.abspath(__file__))
im = Image.open(os.path.join(H, '..', '..', 'src', 'assets', 'banner.png')).convert('RGB').crop((30, 40, 800, 640))
mask = Image.new('L', im.size, 0)
ImageDraw.Draw(mask).ellipse((30, 20, 740, 580), fill=255)
im.putalpha(mask.filter(ImageFilter.GaussianBlur(28)))
im.save(os.path.join(H, '..', 'assets', 'helmet.png'))
