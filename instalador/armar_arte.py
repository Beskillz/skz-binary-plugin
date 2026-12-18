# Arma el arte del instalador de SKZ BINARY (fondo, lateral, icono chico y los cuadros del avatar) en la carpeta que se le diga.
# Es el instalador de SKZ COSMOS (oscuro, «seguime» y el avatar de BE SKILLZ bailando la Macarena al final) con la cara de
# SKZ BINARY: las dos estrellas enlazadas del icono (blanca el bombo, dorada el bajo; hasta la 0.3.1 era celeste) y la curva dorada del bombeo.
# El icono NO se toca acá: lo arma herramientas\icono.py.
# Los cuadros del avatar son los de SKZ COSMOS: C:\dev\skzc-avatar\frames. Uso: py instalador\armar_arte.py [carpeta de salida] [carpeta de cuadros]
import os, sys, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

cuadros = sys.argv[2] if len(sys.argv) > 2 else r'C:\dev\skzc-avatar\frames'
out = sys.argv[1] if len(sys.argv) > 1 else r'C:\dev\skzb-build\instalador-arte'
os.makedirs(out, exist_ok=True)
NEGRO, BRASA, BLANCO, DORADO = (5, 6, 8), (251, 44, 69), (245, 246, 250), (248, 169, 0)


def sumar(a, b):
    return Image.fromarray(np.clip(np.asarray(a).astype('int16') + np.asarray(b).astype('int16'), 0, 255).astype('uint8'))


def encima(a, b):   # queda el más claro de los dos: los anillos no se lavan con el brillo de atrás
    return Image.fromarray(np.maximum(np.asarray(a), np.asarray(b)))


def cielo(w, h, manchas, puntos=0, semilla=3):
    """Casi negro, con manchas de luz suaves y polvo fino."""
    im = Image.new('RGB', (w, h), NEGRO)
    d = ImageDraw.Draw(im); r = random.Random(semilla)
    for _ in range(puntos):
        x, y, v = r.random() * w, r.random() * h, r.randint(18, 60)
        d.point((x, y), fill=(v, v, v + 6))
    capa = Image.new('RGB', (w, h), (0, 0, 0)); dc = ImageDraw.Draw(capa)
    for (cx, cy, rr, c, a) in manchas:
        dc.ellipse((cx * w - rr * w, cy * h - rr * w, cx * w + rr * w, cy * h + rr * w), fill=tuple(int(v * a) for v in c))
    return sumar(im, capa.filter(ImageFilter.GaussianBlur(w * 0.11)))


def binaria(tam, fondo=True, curva=False):
    """Las dos estrellas enlazadas del icono, con su brillo. Con curva=True, abajo va la forma del bombeo."""
    S = tam * 4
    im = cielo(S, S, [(0.5, 0.5, 0.36, DORADO, 0.10)], 0) if fondo else Image.new('RGB', (S, S), (0, 0, 0))
    capa = Image.new('RGB', (S, S), (0, 0, 0)); d = ImageDraw.Draw(capa)
    cy, R, g = S * (0.44 if curva else 0.5), S * 0.215, int(S * 0.052)
    for cx, color in ((S * 0.365, BLANCO), (S * 0.635, DORADO)):
        d.ellipse((cx - R, cy - R, cx + R, cy + R), outline=color, width=g)
        r = R * 0.30
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=color)
    # el enlace: el anillo blanco pasa por arriba del dorado en un tramo
    cx = S * 0.365
    d.arc((cx - R, cy - R, cx + R, cy + R), 300, 20, fill=BLANCO, width=g)
    if curva:   # la forma clásica: baja con el golpe y vuelve
        x0, x1, yb, yt = S * 0.16, S * 0.84, S * 0.90, S * 0.78
        pts = []
        for i in range(0, 201):
            t = i / 200.0
            v = min(1.0, (t / 0.45) ** 1.8)
            pts.append((x0 + (x1 - x0) * t, yb - (yb - yt) * v))
        d.line(pts, fill=DORADO, width=int(S * 0.014), joint='curve')
    brillo = capa.filter(ImageFilter.GaussianBlur(S * 0.03)).point(lambda v: int(v * 0.42))   # suave: con el brillo entero el color quedaba blanco
    im = encima(sumar(im, brillo), capa)
    return im.resize((tam, tam), Image.LANCZOS)


def letra(tam, negrita=True):
    for f in (r'C:\Windows\Fonts\bahnschrift.ttf', r'C:\Windows\Fonts\segoeuib.ttf' if negrita else r'C:\Windows\Fonts\segoeui.ttf'):
        if os.path.exists(f):
            ft = ImageFont.truetype(f, tam)
            try:
                if 'bahn' in f: ft.set_variation_by_name('Bold' if negrita else 'Regular')
            except Exception: pass
            return ft
    return ImageFont.load_default()


def centrado(dr, y, txt, ft, color, w, esp=0):
    ancho = sum(dr.textlength(ch, font=ft) + esp for ch in txt) - esp; x = (w - ancho) / 2
    for ch in txt: dr.text((x, y), ch, font=ft, fill=color); x += dr.textlength(ch, font=ft) + esp


# 1) el fondo de todas las páginas
cielo(1400, 1000, [(0.05, 0.05, 0.24, BRASA, 0.13), (1.0, 1.0, 0.26, DORADO, 0.16)], 900).save(os.path.join(out, 'fondo.png'))

# 2) el lateral de la bienvenida
W, H = 328, 628
lat = cielo(W, H, [(0.5, 0.28, 0.42, BRASA, 0.15), (0.5, 0.36, 0.22, DORADO, 0.14)], 220)
i2 = binaria(240, False, True).convert('RGB')
pegado = Image.new('RGB', (W, H), (0, 0, 0)); pegado.paste(i2, ((W - 240) // 2, 60)); lat = encima(lat, pegado)
dr = ImageDraw.Draw(lat)
centrado(dr, 318, 'SKZ', letra(46), BRASA, W, 6); centrado(dr, 368, 'BINARY', letra(46), (245, 245, 250), W, 6)
centrado(dr, 434, 'SIDECHAIN + FASE', letra(13, False), (200, 205, 215), W, 4)
centrado(dr, 470, 'una perilla · 16 formas · fase auto', letra(12, False), (150, 158, 172), W, 0)
centrado(dr, 566, 'SKZ MACHINES', letra(12), DORADO, W, 4); centrado(dr, 588, 'por BE SKILLZ', letra(12, False), (170, 175, 185), W, 2)
lat.save(os.path.join(out, 'lateral.bmp'))

# 3) el icono chico de arriba a la derecha
binaria(220).save(os.path.join(out, 'chico.bmp'))

# 4) los cuadros del avatar, con un brillo cálido en el piso
fw, fh = 264, 506
base = cielo(fw, fh, [(0.5, 0.42, 0.50, BRASA, 0.13), (0.5, 0.50, 0.30, DORADO, 0.16)], 120)
piso = Image.new('RGB', (fw, fh), (0, 0, 0)); ImageDraw.Draw(piso).ellipse((fw * 0.12, fh * 0.865, fw * 0.88, fh * 0.955), fill=(150, 78, 30))
base = sumar(base, piso.filter(ImageFilter.GaussianBlur(9)))
db = ImageDraw.Draw(base); centrado(db, fh - 22, 'BE SKILLZ', letra(11), (210, 214, 224), fw, 5)
nombres = sorted(f for f in os.listdir(cuadros) if f.endswith('.png'))
for k, n in enumerate(nombres):
    av = Image.open(os.path.join(cuadros, n)).convert('RGBA').resize((fw, int(fw * 760 / 400)), Image.LANCZOS)
    c = base.copy(); c.paste(av, (0, fh - av.height - 14), av); c.save(os.path.join(out, 'av%03d.bmp' % k))
print('cuadros', len(nombres), '->', out)
