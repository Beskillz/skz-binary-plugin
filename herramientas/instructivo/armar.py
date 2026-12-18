# -*- coding: utf-8 -*-
"""Arma el instructivo de SKZ BINARY en PDF (castellano e inglés), con el mismo molde que el de SKZ COSMOS.

    py -I herramientas/instructivo/armar.py [--fotos] [--app "ruta de SKZ BINARY.exe"]

Con --fotos primero le saca las fotos a la app armada (muda y sin tocar nada guardado, con probar.ps1), las recorta y las deja chicas
en herramientas/instructivo/fotos (eso es lo que va a git). Deja:
    instructivo/SKZ-BINARY-instructivo.pdf   (castellano)
    instructivo/SKZ-BINARY-manual-en.pdf     (inglés)
Los instala el instalador y los abre el botón «?». Se imprimen con Chrome sin ventana (o Edge si no hay Chrome)."""
import base64, html, os, pathlib, shutil, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import textos as T

AQUI = pathlib.Path(__file__).resolve().parent
RAIZ = AQUI.parent.parent
FOTOS = AQUI / 'fotos'
SALIDA = RAIZ / 'instructivo'
VERSION = (RAIZ / 'VERSION').read_text(encoding='utf-8').strip()
APP = r'C:\dev\skzb-proxima\SKZBinary_artefacts\Release\Standalone\SKZ BINARY.exe'

# ── 1. las fotos: qué se le pide a la app y qué pedazo se usa (en la ventana de 1100 × 620; el emisor, 560 × 500) ──
TOMAS = {
    'ventana': ('SKZ_TOCAR=1', {'ventana': None, 'formas': (4, 416, 910, 614)}),
    'fase': ('SKZ_TOCAR=1;SKZ_BAJO=2;SKZ_FASE_AUTO=1;SKZ_BUSCA=2.75', {'fase': (4, 56, 1096, 416)}),
    'emisor': ('SKZ_COMO_PLUGIN=1;SKZ_ROL=bombo;SKZ_BOMBO_HZ=53.6', {'emisor': None}),
    'avanzado': ('SKZ_TOCAR=1;SKZ_AVANZADO=1;SKZ_GESTOS=2', {'avanzado': (4, 108, 824, 434)}),
    'mandos': ('SKZ_TOCAR=1;SKZ_AVANZADO=1', {'amano': (824, 108, 1094, 434), 'mandos': (166, 434, 912, 614)}),
}
def sacar_fotos(app):
    from PIL import Image
    crudas = pathlib.Path(tempfile.mkdtemp(prefix='skzb-fotos-'))
    for idioma in ('es', 'en'):
        destino = FOTOS / idioma
        destino.mkdir(parents=True, exist_ok=True)
        for toma, (extra, pedazos) in TOMAS.items():
            nombre = f'{toma}-{idioma}'
            subprocess.run(['powershell', '-ExecutionPolicy', 'Bypass', '-File', str(RAIZ / 'herramientas' / 'probar.ps1'), '-Salida', str(crudas), '-Nombre', nombre,
                            '-Espera', '6.4', '-Exe', app, '-Extra', f'SKZ_COMO_INSTALADA=1;SKZ_TAMANO=1.6;SKZ_IDIOMA={idioma};{extra}'], check=True)
            im = Image.open(crudas / f'{nombre}.png').convert('RGB')
            k = im.width / (560 if toma == 'emisor' else 1100)
            for pedazo, caja in pedazos.items():
                q = im if caja is None else im.crop(tuple(round(v * k) for v in caja))
                tope = 1500 if pedazo in ('ventana', 'fase', 'avanzado', 'formas') else 900
                if q.width > tope: q = q.resize((tope, round(q.height * tope / q.width)), Image.LANCZOS)
                q.save(destino / f'{pedazo}.jpg', quality=86, optimize=True, progressive=True)
    shutil.rmtree(crudas, ignore_errors=True)

IDIOMA = ['es']
def img(nombre):
    return 'data:image/jpeg;base64,' + base64.b64encode((FOTOS / IDIOMA[0] / f'{nombre}.jpg').read_bytes()).decode()
def recurso(nombre, tipo):
    return f'data:{tipo};base64,' + base64.b64encode((RAIZ / 'recursos' / nombre).read_bytes()).decode()

# ── 2. las páginas ──
CSS = '''
@page { size: A4; margin: 0 }
* { box-sizing: border-box; margin: 0; padding: 0 }
html, body { background: #050506 }
body { font-family: "Segoe UI", "Helvetica Neue", Arial, sans-serif; color: #c9d1d8; font-size: 10.8pt; line-height: 1.45 }
b { color: #fff; font-weight: 600 }
.pag { width: 210mm; height: 297mm; position: relative; overflow: hidden; page-break-after: always; break-after: page;
       padding: 15mm 15mm 13mm; background: radial-gradient(120% 60% at 15% 0%, #141720 0%, #07080b 55%, #050506 100%) }
.pag:last-child { page-break-after: auto; break-after: auto }
.estrellas { position: absolute; inset: 0; pointer-events: none }
.cab { display: flex; align-items: baseline; gap: 4mm; border-bottom: 1px solid rgba(248,169,0,.55); padding-bottom: 2.6mm; margin-bottom: 5mm; position: relative }
.cab .num { font-family: Bahnschrift, "DIN Alternate", "Segoe UI", sans-serif; color: #f8a900; font-size: 13pt; letter-spacing: .12em }
.cab h1 { font-family: Bahnschrift, "DIN Alternate", "Segoe UI", sans-serif; font-weight: 600; color: #fff; font-size: 22pt; letter-spacing: .14em; text-transform: uppercase; line-height: 1 }
.cab .sub { color: #8c959d; font-size: 10.5pt }
.pie { position: absolute; left: 15mm; right: 15mm; bottom: 7mm; display: flex; justify-content: space-between; color: #5d656c; font-size: 7.8pt; letter-spacing: .08em }
.pie .marca { font-family: Bahnschrift, "Segoe UI", sans-serif; text-transform: uppercase }
.foto { width: 100%; border-radius: 3mm; border: 1px solid rgba(201,209,216,.14); display: block; box-shadow: 0 0 8mm rgba(248,169,0,.06) }
h2 { font-family: Bahnschrift, "Segoe UI", sans-serif; font-weight: 600; color: #f8a900; font-size: 9.6pt; letter-spacing: .16em; text-transform: uppercase; margin: 4.2mm 0 1.6mm }
p + p { margin-top: 1.6mm }
ul.lee { list-style: none }
ul.lee li { position: relative; padding-left: 5mm; margin: .9mm 0 }
ul.lee li::before { content: ""; position: absolute; left: .6mm; top: 2.05mm; width: 1.9mm; height: 1.9mm; border-radius: 50%; background: #f8a900; box-shadow: 0 0 2mm rgba(248,169,0,.6) }
.caja { margin-top: 4mm; padding: 3mm 4mm; border: 1px solid rgba(248,169,0,.35); border-radius: 2.5mm; background: rgba(248,169,0,.05) }
.caja h2 { margin-top: 0 }
.dos { display: grid; grid-template-columns: 1fr 1fr; gap: 5mm }
.ic { vertical-align: -3px }
/* portada */
.portada { display: flex; flex-direction: column; justify-content: center; align-items: center; text-align: center; padding: 20mm }
.portada .gal { width: 96mm; height: 96mm; border-radius: 50%; box-shadow: 0 0 40mm rgba(248,169,0,.25) }
.portada .logo { width: 118mm; margin-top: 12mm }
.portada .titulo { font-family: Bahnschrift, "Segoe UI", sans-serif; color: #f8a900; font-size: 15pt; letter-spacing: .5em; text-transform: uppercase; margin-top: 7mm }
.portada .bajada { color: #fff; font-size: 13pt; margin-top: 5mm; max-width: 140mm }
.portada .nota { color: #8c959d; font-size: 9.5pt; margin-top: 3mm }
.portada .firma { position: absolute; bottom: 14mm; left: 0; right: 0; color: #8c959d; font-size: 8.5pt; letter-spacing: .14em; text-transform: uppercase; font-family: Bahnschrift, "Segoe UI", sans-serif }
/* pasos e índice */
.paso { display: grid; grid-template-columns: 9mm 1fr; gap: 3mm; margin-bottom: 3.6mm }
.paso .n { width: 9mm; height: 9mm; border-radius: 50%; border: 1px solid #f8a900; color: #f8a900; display: flex; align-items: center; justify-content: center; font-family: Bahnschrift, sans-serif; font-size: 12pt }
.paso h3 { color: #fff; font-size: 11pt; font-weight: 600; margin-bottom: .6mm }
.indice { columns: 2; column-gap: 8mm; margin-top: 1mm }
.indice div { display: flex; justify-content: space-between; border-bottom: 1px dotted rgba(201,209,216,.18); padding: 1.1mm 0; break-inside: avoid }
.indice span:last-child { color: #f8a900; font-family: Bahnschrift, sans-serif }
/* ventana con números */
.anotada { position: relative }
.anotada .m { position: absolute; width: 4.6mm; height: 4.6mm; margin: -2.3mm 0 0 -2.3mm; border-radius: 50%; background: #f8a900; color: #050506; font: 700 8pt Bahnschrift, sans-serif;
              display: flex; align-items: center; justify-content: center; box-shadow: 0 0 0 .7mm rgba(5,5,6,.85), 0 0 4mm rgba(248,169,0,.8) }
ol.marcas { list-style: none; columns: 2; column-gap: 7mm; margin-top: 4mm; font-size: 9.4pt }
ol.marcas li { display: grid; grid-template-columns: 6.5mm 1fr; margin-bottom: 1.5mm; break-inside: avoid }
ol.marcas li span { color: #f8a900; font: 700 9pt Bahnschrift, sans-serif }
.boton { display: grid; grid-template-columns: 8mm 1fr; gap: 2mm; margin: 1.6mm 0; align-items: start }
.boton .cuadro { width: 7mm; height: 7mm; border-radius: 1.6mm; border: 1px solid rgba(201,209,216,.25); display: flex; align-items: center; justify-content: center; background: rgba(201,209,216,.05) }
.menu-foto { width: 76mm; border-radius: 3mm; box-shadow: 0 0 10mm rgba(248,169,0,.12) }
.redes { display: grid; grid-template-columns: repeat(3, 1fr); gap: 4mm; margin-top: 3mm }
.redes a { display: block; text-decoration: none; padding: 3.5mm; border-radius: 2.5mm; border: 1px solid rgba(248,169,0,.45); background: rgba(248,169,0,.06) }
.redes a b { display: block; font-size: 11pt } .redes a span { color: #f8a900; font-size: 8.6pt }
.apretada { font-size: 9.6pt; line-height: 1.36 } .apretada .boton { margin: 1.1mm 0 } .apretada h2 { margin-top: 3.4mm }
b.v { color: #2fd36f } b.r { color: #ff4a5c }
.costado { display: grid; grid-template-columns: 56mm 1fr; gap: 6mm; margin-top: 5mm; align-items: center } .costado h2 { margin-top: 0 }
.marca-grande { font-family: Bahnschrift, "Segoe UI", sans-serif; font-weight: 600; font-size: 46pt; letter-spacing: .2em; color: #fff; margin-top: 12mm }
.marca-grande i { font-style: normal; color: #fb2c45 }
.chica { color: #8c959d; font-size: 8.6pt }
'''

def estrellas(semilla, n=70):
    import random
    r = random.Random(semilla)
    puntos = ''.join(f'<circle cx="{r.random() * 210:.1f}" cy="{r.random() * 297:.1f}" r="{(0.28 if r.random() < .15 else 0.16):.2f}" '
                     f'fill="{"#cfe3ff" if r.random() < .2 else "#c9d1d8"}" opacity="{0.15 + r.random() * 0.45:.2f}"/>' for _ in range(n))
    return f'<svg class="estrellas" viewBox="0 0 210 297" preserveAspectRatio="none">{puntos}</svg>'

def pie(idioma, n):
    return f'<div class="pie"><span class="marca">SKZ BINARY · {html.escape(T.FINAL[idioma]["version"])} {VERSION}</span><span>{n}</span><span class="marca">SKZ MACHINES · BE SKILLZ</span></div>'

def cab(num, titulo, sub):
    return f'<div class="cab"><span class="num">{num}</span><h1>{html.escape(titulo)}</h1><span class="sub">{html.escape(sub)}</span></div>'

def bloques(lista):
    sale = ''
    for titulo, cuerpo in lista:
        sale += f'<h2>{html.escape(titulo)}</h2>'
        sale += f'<p>{cuerpo}</p>' if isinstance(cuerpo, str) else '<ul class="lee">' + ''.join(f'<li>{x}</li>' for x in cuerpo) + '</ul>'
    return sale

def armar(idioma):
    IDIOMA[0] = idioma
    ver = T.FINAL[idioma]['version']
    po, ini, se, fi = T.PORTADA[idioma], T.INICIO[idioma], T.SENCILLO[idioma], T.FINAL[idioma]
    titulos = [None, ini['titulo'], se['titulo']] + [p[idioma]['titulo'] for p in T.PAGINAS] + [fi['titulo']]
    pag = []
    pag.append(f'''<section class="pag portada">{estrellas(1, 160)}<div class="gal" style="background: url({recurso('icono-512.png', 'image/png')}) center / 112%"></div>
      <div class="marca-grande"><i>SKZ</i> BINARY</div><div class="titulo">{html.escape(po['titulo'])}</div><div class="bajada">{html.escape(po['bajada'])}</div>
      <div class="nota">{html.escape(po['nota'])}</div><div class="firma">SKZ MACHINES · BE SKILLZ · {html.escape(ver)} {VERSION}</div></section>''')
    pasos = ''.join(f'<div class="paso"><div class="n">{i + 1}</div><div><h3>{html.escape(a)}</h3><p>{b}</p></div></div>' for i, (a, b) in enumerate(ini['pasos']))
    indice = ''.join(f'<div><span>{html.escape(t)}</span><span>{i + 1}</span></div>' for i, t in enumerate(titulos) if i >= 1)
    pag.append(f'''<section class="pag">{estrellas(2)}{cab('02', ini['titulo'], ini['sub'])}{pasos}
      <div class="dos"><div><h2>{html.escape(ini['a_t'])}</h2><p>{ini['a']}</p></div><div><h2>{html.escape(ini['b_t'])}</h2><p>{ini['b']}</p></div></div>
      <h2>{html.escape(ini['indice_t'])}</h2><div class="indice">{indice}</div>{pie(idioma, 2)}</section>''')
    marcas = ''.join(f'<div class="m" style="left:{x / 11:.2f}%;top:{y / 6.2:.2f}%">{i + 1}</div>' for i, (x, y) in enumerate(T.SENCILLO_MARCAS[idioma]))
    lista = ''.join(f'<li><span>{i + 1}</span><div>{t}</div></li>' for i, t in enumerate(se['marcas']))
    pag.append(f'''<section class="pag">{estrellas(3)}{cab('03', se['titulo'], se['sub'])}<div class="anotada"><img class="foto" src="{img('ventana')}">{marcas}</div>
      <ol class="marcas">{lista}</ol><h2>{html.escape(se['bloques_t'])}</h2><ul class="lee">{''.join(f'<li>{x}</li>' for x in se['bloques'])}</ul>{pie(idioma, 3)}</section>''')
    for i, p in enumerate(T.PAGINAS):
        n, t = i + 4, p[idioma]
        if p['foto'] is None: foto = ''
        else: foto = f'<img class="foto" style="width:{p.get("ancho", 100)}%;margin:0 auto" src="{img(p["foto"])}">'
        cuerpo = bloques(t['bloques'])
        if 'costado' in p:
            k, cual = p['costado']
            cuerpo = (bloques(t['bloques'][:k]) + f'<div class="costado"><img class="foto" src="{img(cual)}"><div>{bloques(t["bloques"][k:k + 1])}</div></div>' + bloques(t['bloques'][k + 1:]))
        pag.append(f'<section class="pag">{estrellas(10 + i)}{cab(f"{n:02d}", t["titulo"], t["sub"])}{foto}{cuerpo}{pie(idioma, n)}</section>')
    n = len(pag) + 1
    redes = ''.join(f'<a href="{u}"><b>{html.escape(a)}</b><span>{html.escape(b)}</span></a>' for a, b, u in T.REDES)
    pag.append(f'''<section class="pag">{estrellas(41)}{cab(f"{n:02d}", fi['titulo'], fi['sub'])}{bloques(fi['bloques'])}
      <div class="caja" style="margin-top:7mm"><h2>{html.escape(fi['seguime'])}</h2><div class="redes">{redes}</div></div>{pie(idioma, n)}</section>''')
    return f'<!doctype html><html lang="{idioma}"><head><meta charset="utf-8"><title>SKZ BINARY · {html.escape(po["titulo"])}</title><style>{CSS}</style></head><body>{"".join(pag)}</body></html>', len(pag)

def chrome():
    for c in [r'C:\Program Files\Google\Chrome\Application\chrome.exe', r'C:\Program Files (x86)\Google\Chrome\Application\chrome.exe',
              os.path.expandvars(r'%LOCALAPPDATA%\Google\Chrome\Application\chrome.exe'), r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe']:
        if os.path.exists(c): return c
    sys.exit('No encontré Chrome ni Edge')

def imprimir(doc, destino):
    tmp = pathlib.Path(tempfile.mkdtemp(prefix='skzb-manual-'))
    h = tmp / 'manual.html'
    h.write_text(doc, encoding='utf-8')
    perfil = tmp / 'perfil'
    r = subprocess.run([chrome(), '--headless=new', '--disable-gpu', '--no-first-run', f'--user-data-dir={perfil}', '--no-pdf-header-footer',
                        '--print-to-pdf-no-header', f'--print-to-pdf={destino}', h.as_uri()], capture_output=True, text=True, timeout=180)
    shutil.rmtree(tmp, ignore_errors=True)
    if not destino.exists(): sys.exit('Chrome no dejó el PDF: ' + r.stderr[-400:])

if __name__ == '__main__':
    if '--fotos' in sys.argv: sacar_fotos(sys.argv[sys.argv.index('--app') + 1] if '--app' in sys.argv else APP)
    SALIDA.mkdir(exist_ok=True)
    for idioma, nombre in (('es', 'SKZ-BINARY-instructivo.pdf'), ('en', 'SKZ-BINARY-manual-en.pdf')):
        doc, n = armar(idioma)
        imprimir(doc, SALIDA / nombre)
        print(nombre, n, 'páginas', (SALIDA / nombre).stat().st_size, 'bytes')
