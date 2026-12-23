#!/usr/bin/env python3
"""Genera el tema de GRUB de Arcris en data/bash/config/grub/.

Un solo diseño (gris oscuro, logo de Arch centrado, menú con iconos y la cuenta
atrás como una línea que avanza por el borde superior) en dos tamaños:

    arcris-1080p/    para pantallas de hasta 1920x1080
    arcris-2k/       para pantallas de 2560x1440 o más

GRUB no cambia el tamaño de las letras ni de los iconos con la resolución: por
eso hay una carpeta por tamaño, con todo un 33% más grande en la de 2K. El
instalador copia la que corresponde a la pantalla (arranque/grub.sh).

Cada carpeta está lista para copiar a /boot/grub/themes/:
    theme.txt        descripción del tema (posiciones en %)
    background.png   fondo
    logo.png         logo oficial de Arch Linux
    icons/*.png      icono de cada tipo de entrada (arch, advanced, uefi-firmware…)
    select_*.png     recuadro de la entrada seleccionada
    linea_*.png      línea de la cuenta atrás
    *.pf2            letras en el formato de GRUB

Funciona igual en BIOS y en UEFI: GRUB dibuja el tema con su terminal gráfica.

Uso:  python3 tools/grub-temas/generar.py
Necesita: python-pillow, grub (grub-mkfont) y librsvg (rsvg-convert).

El logo es el oficial de Arch Linux, tal como lo instala el paquete «filesystem»
en /usr/share/pixmaps. «Arch Linux» y su logo son marcas del proyecto Arch Linux.
"""
import io
import os
import random
import shutil
import subprocess
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

RAIZ = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SALIDA = os.path.join(RAIZ, "data", "bash", "config", "grub")
LOGO_ARCH = "/usr/share/pixmaps/archlinux-logo.svg"

# Letra: Inter (licencia SIL OFL 1.1). Se busca en estos sitios, en orden.
FUENTES = {
    "Regular": [
        os.path.expanduser("~/.local/share/fonts/Inter/static/Inter_18pt-Regular.ttf"),
        "/usr/share/fonts/inter/Inter-Regular.otf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
    ],
    "Bold": [
        os.path.expanduser("~/.local/share/fonts/Inter/static/Inter_18pt-SemiBold.ttf"),
        "/usr/share/fonts/inter/Inter-SemiBold.otf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
    ],
}
LICENCIAS_LETRA = [
    os.path.expanduser("~/.local/share/fonts/Inter/OFL.txt"),
    "/usr/share/licenses/inter-font/LICENSE.txt",
]

AZUL_ARCH = (23, 147, 209)
AYUDA = "↑ ↓  elegir      Enter  arrancar      E  editar      C  consola"

# Tamaños del diseño a 1080p; cada variante los multiplica por su escala.
VARIANTES = {
    "arcris-1080p": 1.0,          # fondo 1920x1080
    "arcris-2k": 4 / 3,           # fondo 2560x1440
}

# GRUB da a la barra de progreso un alto mínimo de unos 28 píxeles (y no deja
# colocarla por encima de la pantalla). Para que se vea como una línea fina, la
# barra empieza en el borde superior y solo lleva color su franja de arriba; el
# resto es transparente.
ALTO_MINIMO_BARRA = 28


def hexa(color):
    return "#%02x%02x%02x" % tuple(color[:3])


def degradado(ancho, alto, arriba, abajo):
    """Degradado vertical."""
    columna = Image.new("RGB", (1, alto))
    for y in range(alto):
        t = y / (alto - 1)
        columna.putpixel((0, y), tuple(int(arriba[i] + (abajo[i] - arriba[i]) * t) for i in range(3)))
    return columna.resize((ancho, alto))


def ruido(img, fuerza=2, semilla=7):
    """Un poco de grano: evita las bandas que salen en los degradados suaves."""
    ancho, alto = img.size
    rnd = random.Random(semilla)
    grano = Image.new("L", (ancho // 2, alto // 2))
    grano.putdata([128 + rnd.randint(-fuerza * 4, fuerza * 4) for _ in range((ancho // 2) * (alto // 2))])
    grano = grano.resize((ancho, alto), Image.BILINEAR)
    capa = Image.merge("RGB", (grano, grano, grano))
    return ImageChops.overlay(img, Image.blend(Image.new("RGB", img.size, (128, 128, 128)), capa, 0.35))


def resplandor(img, centro, radio, color, alfa):
    """Mancha de luz difusa. Se dibuja a 1/8 de tamaño y se amplía: así el
    difuminado queda liso (a tamaño real deja franjas)."""
    ancho, alto = img.size
    k = 8
    capa = Image.new("RGBA", (ancho // k, alto // k), color + (0,))
    d = ImageDraw.Draw(capa)
    x, y, r = centro[0] / k, centro[1] / k, radio / k
    d.ellipse([x - r, y - r, x + r, y + r], fill=color + (alfa,))
    capa = capa.filter(ImageFilter.GaussianBlur(r * 0.6)).resize((ancho, alto), Image.BICUBIC)
    base = img.convert("RGBA")
    base.alpha_composite(capa)
    return base.convert("RGB")


def redondeado(tam, radio, relleno, escala=4):
    """Rectángulo de esquinas redondeadas con bordes suaves (RGBA)."""
    w, h = tam
    big = Image.new("RGBA", (w * escala, h * escala), (0, 0, 0, 0))
    ImageDraw.Draw(big).rounded_rectangle([0, 0, w * escala - 1, h * escala - 1], radio * escala, fill=relleno)
    return big.resize((w, h), Image.LANCZOS)


def tres_piezas(img, borde, carpeta, prefijo):
    """Corta una imagen en izquierda, centro y derecha. La imagen ya tiene el
    alto de la fila, así que GRUB solo estira el centro a lo ancho. (Con piezas
    arriba y abajo GRUB baja el texto de la entrada seleccionada y tapa la
    siguiente.)"""
    w, h = img.size
    img.crop((0, 0, borde, h)).save(os.path.join(carpeta, f"{prefijo}_w.png"))
    img.crop((borde, 0, w - borde, h)).save(os.path.join(carpeta, f"{prefijo}_c.png"))
    img.crop((w - borde, 0, w, h)).save(os.path.join(carpeta, f"{prefijo}_e.png"))


def fuente(estilo):
    for ruta in FUENTES[estilo]:
        if os.path.exists(ruta):
            return ruta
    sys.exit(f"No se encontró ninguna letra para {estilo}: {FUENTES[estilo]}")


def letras(carpeta, tamanos):
    """Convierte la letra al formato de GRUB. Devuelve el nombre de cada una,
    leído del propio archivo (grub-mkfont le añade el estilo y el tamaño)."""
    nombres = {}
    for clave, (estilo, tam) in tamanos.items():
        familia = "Arcris" if estilo == "Regular" else "Arcris Negrita"
        salida = os.path.join(carpeta, f"arcris-{estilo.lower()}-{tam}.pf2")
        subprocess.run(["grub-mkfont", "-s", str(tam), "-n", familia, "-o", salida, fuente(estilo)],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        datos = open(salida, "rb").read()
        i = datos.find(b"NAME")
        largo = int.from_bytes(datos[i + 4:i + 8], "big")
        nombres[clave] = datos[i + 8:i + 8 + largo].rstrip(b"\0").decode()
    return nombres


def svg(origen, alto):
    """Convierte un SVG en imagen con el alto pedido."""
    salida = subprocess.run(["rsvg-convert", "-h", str(alto), "-f", "png", origen],
                            check=True, capture_output=True).stdout
    return Image.open(io.BytesIO(salida)).convert("RGBA")


def iconos(carpeta, lado, color=(255, 255, 255, 235)):
    """Iconos de las entradas. GRUB elige el icono por la «clase» de la entrada:
    arch (el sistema), advanced (opciones avanzadas), uefi-firmware, snapshots
    (instantáneas de btrfs), windows y gnu-linux (otros sistemas detectados)."""
    destino = os.path.join(carpeta, "icons")
    os.makedirs(destino)
    k = 8                                   # se dibujan 8 veces más grandes y se reducen
    u = lado * k / 32.0                     # unidad: 1/32 del lado

    def lienzo():
        img = Image.new("RGBA", (lado * k, lado * k), (0, 0, 0, 0))
        return img, ImageDraw.Draw(img)

    def guardar(img, *nombres):
        img = img.resize((lado, lado), Image.LANCZOS)
        for nombre in nombres:
            img.save(os.path.join(destino, nombre + ".png"))

    # Arch: el logo oficial
    arch = Image.new("RGBA", (lado, lado), (0, 0, 0, 0))
    glifo = svg(LOGO_ARCH, lado - 2)
    arch.alpha_composite(glifo, ((lado - glifo.width) // 2, 1))
    for nombre in ("arch", "archlinux"):
        arch.save(os.path.join(destino, nombre + ".png"))

    # Opciones avanzadas: tres deslizadores
    img, d = lienzo()
    for i, pomo in enumerate((0.68, 0.34, 0.56)):
        y = (8 + i * 8) * u
        d.rounded_rectangle([4 * u, y - u, 28 * u, y + u], u, fill=color)
        x = (4 + 24 * pomo) * u
        d.ellipse([x - 3.4 * u, y - 3.4 * u, x + 3.4 * u, y + 3.4 * u], fill=color)
        d.ellipse([x - 1.6 * u, y - 1.6 * u, x + 1.6 * u, y + 1.6 * u], fill=(0, 0, 0, 0))
    guardar(img, "advanced", "submenu")

    # Firmware UEFI: un chip
    img, d = lienzo()
    d.rounded_rectangle([8 * u, 8 * u, 24 * u, 24 * u], 2.5 * u, outline=color, width=int(2.2 * u))
    d.rounded_rectangle([12.5 * u, 12.5 * u, 19.5 * u, 19.5 * u], u, fill=color)
    for i in range(3):
        p = (11 + i * 5) * u
        for x0, y0, x1, y1 in ((p - u, 3 * u, p + u, 7 * u), (p - u, 25 * u, p + u, 29 * u),
                               (3 * u, p - u, 7 * u, p + u), (25 * u, p - u, 29 * u, p + u)):
            d.rounded_rectangle([x0, y0, x1, y1], u, fill=color)
    guardar(img, "uefi-firmware", "efi", "uefi")

    # Instantáneas: un reloj
    img, d = lienzo()
    d.ellipse([4 * u, 4 * u, 28 * u, 28 * u], outline=color, width=int(2.4 * u))
    d.line([16 * u, 9.5 * u, 16 * u, 16 * u, 21 * u, 19 * u], fill=color, width=int(2.4 * u), joint="curve")
    guardar(img, "snapshots", "recovery")

    # Windows: cuatro cuadros
    img, d = lienzo()
    for cx in (5, 17):
        for cy in (5, 17):
            d.rounded_rectangle([cx * u, cy * u, (cx + 10) * u, (cy + 10) * u], 1.2 * u, fill=color)
    guardar(img, "windows")

    # Otro Linux: una terminal
    img, d = lienzo()
    d.rounded_rectangle([3 * u, 5 * u, 29 * u, 27 * u], 3.5 * u, outline=color, width=int(2.2 * u))
    d.line([8.5 * u, 11.5 * u, 13.5 * u, 16 * u, 8.5 * u, 20.5 * u], fill=color, width=int(2.2 * u), joint="curve")
    d.rounded_rectangle([15.5 * u, 19.4 * u, 22.5 * u, 21.6 * u], u, fill=color)
    guardar(img, "gnu-linux", "linux", "os")


def generar(nombre, escala):
    def px(valor):                          # un tamaño del diseño, en píxeles de esta variante
        return max(1, round(valor * escala))

    carpeta = os.path.join(SALIDA, nombre)
    shutil.rmtree(carpeta, ignore_errors=True)
    os.makedirs(carpeta)

    ancho, alto = px(1920), px(1080)
    fila = px(44)                           # alto de cada entrada del menú
    icono = px(32)
    linea = px(4)                           # grosor de la línea de la cuenta atrás

    f = letras(carpeta, {"item": ("Regular", px(20)), "sel": ("Bold", px(20)), "nota": ("Regular", px(14))})

    logo = svg(LOGO_ARCH, px(210))
    logo.save(os.path.join(carpeta, "logo.png"))
    lw, lh = logo.size
    iconos(carpeta, icono)

    # Fondo: gris liso con un poco de luz detrás del logo
    fondo = degradado(ancho, alto, (51, 51, 55), (44, 44, 48))
    fondo = resplandor(fondo, (ancho // 2, int(alto * 0.31)), px(460), (255, 255, 255), 9)
    ruido(fondo).save(os.path.join(carpeta, "background.png"))

    # Entrada seleccionada: gris claro (no azul: el icono de Arch es azul y se perdería)
    tres_piezas(redondeado((px(60), fila), px(12), (255, 255, 255, 34)), px(16), carpeta, "select")

    # Línea de la cuenta atrás. El «carril» es transparente: solo se ve lo que
    # ya ha avanzado, en azul. Las piezas miden el alto mínimo de la barra y
    # llevan el color solo en su franja superior, pegada al borde de la pantalla.
    alto_barra = max(ALTO_MINIMO_BARRA, linea)
    vacia = Image.new("RGBA", (3, alto_barra), (0, 0, 0, 0))
    llena = Image.new("RGBA", (3, alto_barra), (0, 0, 0, 0))
    llena.paste(AZUL_ARCH + (255,), (0, 0, 3, linea))
    for prefijo, img in (("linea", vacia), ("avance", llena)):
        for pieza in ("w", "c", "e"):
            img.crop((0, 0, 1, alto_barra)).save(os.path.join(carpeta, f"{prefijo}_{pieza}.png"))

    with open(os.path.join(carpeta, "theme.txt"), "w", encoding="utf-8") as salida:
        salida.write(f"""# Arcris — tema de GRUB ({nombre}, pensado para {ancho}x{alto})
# Generado por tools/grub-temas/generar.py: los cambios hechos aquí a mano se
# pierden al volver a generarlo.
title-text: ""
desktop-image: "background.png"
desktop-image-scale-method: "stretch"
desktop-color: "#333337"
terminal-font: "{f["nota"]}"
terminal-left: "10%"
terminal-top: "10%"
terminal-width: "80%"
terminal-height: "80%"

# Cuenta atrás: una línea azul que avanza por el borde superior. La barra mide
# {alto_barra} px (el mínimo de GRUB), pero solo llevan color sus {linea} px de arriba.
+ progress_bar {{
    id = "__timeout__"
    left = 0
    width = 100%
    top = 0
    height = {alto_barra}
    bar_style = "linea_*.png"
    highlight_style = "avance_*.png"
}}

+ image {{
    top = 13%
    left = 50%-{lw // 2}
    width = {lw}
    height = {lh}
    file = "logo.png"
}}

+ boot_menu {{
    left = 31%
    width = 38%
    top = 50%
    height = 34%
    item_font = "{f["item"]}"
    selected_item_font = "{f["sel"]}"
    item_color = "#b8b8bc"
    selected_item_color = "#ffffff"
    item_height = {fila}
    item_padding = 0
    item_spacing = {px(8)}
    icon_width = {icono}
    icon_height = {icono}
    item_icon_space = {px(14)}
    selected_item_pixmap_style = "select_*.png"
    scrollbar = false
}}

+ label {{
    id = "__timeout__"
    top = 88%
    left = 0
    width = 100%
    align = "center"
    text = "Arranca solo en %d s"
    font = "{f["nota"]}"
    color = "#8e8e93"
}}

+ label {{
    top = 94%
    left = 0
    width = 100%
    align = "center"
    text = "{AYUDA}"
    font = "{f["nota"]}"
    color = "{hexa(AZUL_ARCH)}"
}}
""")

    # La letra es Inter (SIL OFL 1.1): su licencia tiene que acompañar a las copias
    for ruta in LICENCIAS_LETRA:
        if os.path.exists(ruta):
            shutil.copy(ruta, os.path.join(carpeta, "LICENCIA-letra-Inter.txt"))
            break

    print(f"generado: {nombre} ({ancho}x{alto})")


if __name__ == "__main__":
    os.makedirs(SALIDA, exist_ok=True)
    # Restos de pruebas anteriores con otros diseños
    for viejo in ("arcris-oscuro", "arcris-azul", "arcris-noche"):
        shutil.rmtree(os.path.join(SALIDA, viejo), ignore_errors=True)
    for nombre, escala in VARIANTES.items():
        generar(nombre, escala)
