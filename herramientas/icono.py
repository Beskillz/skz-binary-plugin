# El ícono de SKZ BINARY: las dos estrellas (el bombo blanco y el bajo dorado, los colores de la ventana desde la 1.0.0), cruzadas, sobre el negro de la familia.
# Uso: py herramientas\icono.py   → recursos\icono-512.png, icono-64.png y skz-binary.ico
import os
from PIL import Image, ImageDraw, ImageFilter

AQUI = os.path.dirname(os.path.abspath(__file__))
REC = os.path.join(os.path.dirname(AQUI), 'recursos')
S = 4            # se dibuja 4 veces más grande y se achica: bordes suaves
N = 512 * S


def hacer():
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    r = int(N * 0.19)
    d.rounded_rectangle((0, 0, N - 1, N - 1), radius=r, fill=(7, 8, 12, 255), outline=(35, 39, 51, 255), width=6 * S)
    # unas estrellas del fondo
    for x, y, t, c in [(0.09, 0.14, 3, (255, 255, 255, 110)), (0.31, 0.86, 2, (255, 255, 255, 80)), (0.57, 0.12, 3, (255, 255, 255, 90)),
                       (0.80, 0.88, 2, (255, 255, 255, 70)), (0.91, 0.20, 3, (255, 255, 255, 100)), (0.16, 0.74, 2, (248, 169, 0, 130))]:
        d.ellipse((x * N - t * S, y * N - t * S, x * N + t * S, y * N + t * S), fill=c)
    cy, R, g = N * 0.5, N * 0.215, int(N * 0.052)
    brillo = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    b = ImageDraw.Draw(brillo)
    for cx, col in [(N * 0.365, (255, 255, 255)), (N * 0.635, (248, 169, 0))]:
        b.ellipse((cx - R, cy - R, cx + R, cy + R), outline=col + (150,), width=g)
    im.alpha_composite(brillo.filter(ImageFilter.GaussianBlur(N * 0.03)))
    d = ImageDraw.Draw(im)
    for cx, col in [(N * 0.365, (255, 255, 255)), (N * 0.635, (248, 169, 0))]:
        d.ellipse((cx - R, cy - R, cx + R, cy + R), outline=col + (255,), width=g)
        p = R * 0.30
        d.ellipse((cx - p, cy - p, cx + p, cy + p), fill=col + (255,))
    return im.resize((512, 512), Image.LANCZOS)


if __name__ == '__main__':
    os.makedirs(REC, exist_ok=True)
    im = hacer()
    im.save(os.path.join(REC, 'icono-512.png'))
    im.resize((64, 64), Image.LANCZOS).save(os.path.join(REC, 'icono-64.png'))
    im.save(os.path.join(REC, 'skz-binary.ico'), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    print('listo:', REC)
