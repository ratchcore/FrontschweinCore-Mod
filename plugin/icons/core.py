"""python3 core.py: makes assets/core.png, the word "CORE" of the launcher's former banner, for the start screen (needs numpy and
opencv-python-headless)."""
import os
from PIL import Image
import numpy as np, cv2
H = os.path.dirname(os.path.abspath(__file__))
im = np.array(Image.open(os.path.join(H, 'helmet-banner.png')).convert('RGB').crop((300, 215, 640, 345))).astype(np.float32)
alpha = np.clip((im[..., 1] - 90) / 90, 0, 1) * np.clip((im[..., 0] - 190) / 40, 0, 1) * np.clip((im[..., 2] - 120) / 60, 0, 1)
n, label, stat, _ = cv2.connectedComponentsWithStats((alpha > 0.5).astype(np.uint8))
keep = np.zeros(alpha.shape, np.uint8)
for i in range(1, n):
    if stat[i, 4] > 250 and stat[i, 1] < 60:        # the four letters, not the sticker below them
        keep[label == i] = 1
alpha *= cv2.dilate(keep, np.ones((3, 3), np.uint8))
Image.fromarray(np.dstack([im, alpha * 255]).astype(np.uint8), 'RGBA').crop((24, 8, 286, 120)).save(os.path.join(H, '..', 'assets', 'core.png'), optimize=True)
