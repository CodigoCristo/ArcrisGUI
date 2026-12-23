#!/bin/bash
# Saca una captura REAL de cada tema de GRUB: arma un disco de arranque con
# GRUB y el tema, lo arranca en QEMU sin ventana y guarda la pantalla.
#
#   capturar.sh [bios|uefi] [tema...]      por defecto: bios y todos los temas
#
# Cada tema se captura a la resolución para la que está hecho (arcris-2k a
# 2560x1440, el resto a 1920x1080). RESOLUCION=1280x720 capturar.sh … la cambia.
#
# Las capturas quedan en tools/grub-temas/capturas/<tema>-<modo>-<resolución>.png
# Necesita: grub, xorriso, mtools, qemu-system-x86_64 y, para uefi, edk2-ovmf.
set -u
AQUI="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
RAIZ="$(cd "$AQUI/../.." && pwd)"
TEMAS="$RAIZ/data/bash/config/grub"
CAPTURAS="$AQUI/capturas"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$CAPTURAS"

MODO="bios"
case "${1:-}" in bios|uefi) MODO="$1"; shift ;; esac
[ $# -gt 0 ] || set -- $(ls "$TEMAS")

for tema in "$@"; do
    [ -f "$TEMAS/$tema/theme.txt" ] || { echo "No existe el tema $tema"; continue; }
    case "$tema" in
        *2k) resolucion="${RESOLUCION:-2560x1440}" ;;
        *)   resolucion="${RESOLUCION:-1920x1080}" ;;
    esac
    disco="$TMP/$tema"
    mkdir -p "$disco/boot/grub/themes"
    cp -r "$TEMAS/$tema" "$disco/boot/grub/themes/"

    # Un menú como el que deja el instalador, con cuenta atrás
    {
        echo "insmod all_video"; echo "insmod gfxterm"; echo "insmod png"; echo "insmod gfxmenu"
        for letra in "$TEMAS/$tema"/*.pf2; do
            echo "loadfont (\$root)/boot/grub/themes/$tema/$(basename "$letra")"
        done
        echo "set gfxmode=$resolucion,auto"
        echo "terminal_output gfxterm"
        echo "set theme=(\$root)/boot/grub/themes/$tema/theme.txt"
        echo "set timeout=20"
        echo "menuentry 'Arch Linux' --class arch --class gnu-linux --class gnu --class os { true }"
        echo "submenu 'Advanced options for Arch Linux' --class advanced { menuentry 'x' { true } }"
        echo "menuentry 'UEFI Firmware Settings' --class uefi-firmware { true }"
    } > "$disco/boot/grub/grub.cfg"

    grub-mkrescue -o "$TMP/$tema.iso" "$disco" >/dev/null 2>&1 || { echo "grub-mkrescue falló con $tema"; continue; }

    firmware=()
    [ "$MODO" = "uefi" ] && firmware=(-bios /usr/share/edk2/x64/OVMF.4m.fd)

    salida="$CAPTURAS/$tema-$MODO-$resolucion.png"
    rm -f "$salida"
    qemu-system-x86_64 -accel kvm -accel tcg -m 512 -cdrom "$TMP/$tema.iso" "${firmware[@]}" \
        -display none -vga none -device VGA,vgamem_mb=64 -serial none -monitor none \
        -qmp "unix:$TMP/qmp.sock,server=on,wait=off" >/dev/null 2>&1 &
    qemu=$!

    python3 - "$TMP/qmp.sock" "$salida" "$MODO" <<'PYFIN'
import json, socket, sys, time
ruta, salida, modo = sys.argv[1:4]
s = socket.socket(socket.AF_UNIX)
for _ in range(50):
    try:
        s.connect(ruta); break
    except OSError:
        time.sleep(0.1)
f = s.makefile("rw")
def orden(nombre, **args):
    f.write(json.dumps({"execute": nombre, "arguments": args}) + "\n"); f.flush()
    while True:
        r = json.loads(f.readline())
        if "return" in r or "error" in r:
            return r
f.readline()
orden("qmp_capabilities")
time.sleep(9 if modo == "uefi" else 5)          # dejar que GRUB dibuje el menú
r = orden("screendump", filename=salida, format="png")
if "error" in r:
    print("screendump:", r["error"].get("desc"))
orden("quit")
PYFIN
    wait "$qemu" 2>/dev/null
    [ -s "$salida" ] && echo "captura: $salida" || echo "sin captura para $tema ($MODO)"
done
