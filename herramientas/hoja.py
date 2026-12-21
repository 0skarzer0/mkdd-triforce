# Hoja de contactos: python hoja.py "cap/a_*.png" hoja.png  (3 columnas; necesita Pillow)
import sys, glob
from PIL import Image
fs = sorted(glob.glob(sys.argv[1])); ims = [Image.open(f).resize((409, 323)) for f in fs]
c = 3; r = (len(ims) + c - 1) // c
W = Image.new('RGB', (409 * c, 323 * r))
for i, im in enumerate(ims): W.paste(im, ((i % c) * 409, (i // c) * 323))
W.save(sys.argv[2])
