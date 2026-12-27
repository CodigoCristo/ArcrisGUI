# ================================================================================================
# escritorios/wm/dwl.sh — Gestor de ventanas: DWL (Wayland)
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="DWL").
#
# dwl no se configura con archivos: se edita su config.h y se recompila. Por eso
# no se instala el paquete, sino que se compila el código de la plantilla, que
# va dentro del instalador (config/dwl/dwl.zip) y no necesita internet:
#
#   .config/src/dwl/        dwl 0.9 (wlroots 0.20) con barra, huecos y colores
#   .config/src/slstatus/   el texto de la derecha de la barra
#   .config/dwl/            sesión: teclado, programas de inicio, atajos, LEEME
#   .config/foot/  .config/mako/  .config/rustyfiles/
#
# Se compilan dos variantes del mismo código:
#   dwl      el normal: funciona en cualquier equipo
#   dwl-fx   con desenfoque y esquinas redondeadas (scenefx): necesita 3D
# /usr/local/bin/dwl-sesion elige una al iniciar sesión.

DWL_SRC="/home/$USER/.config/src"

echo -e "${YELLOW}Instalando dependencias de DWL...${NC}"
# ── Para compilar dwl y slstatus ───────────────────────────────────────────────
install_pacman_chroot_with_retry "wayland"
install_pacman_chroot_with_retry "wayland-protocols"
install_pacman_chroot_with_retry "wlroots0.20"                  # la versión que pide dwl 0.9
install_pacman_chroot_with_retry "libinput"
install_pacman_chroot_with_retry "libxkbcommon"
install_pacman_chroot_with_retry "pixman"
install_pacman_chroot_with_retry "fcft"                         # fuentes de la barra
install_pacman_chroot_with_retry "tllist"
install_pacman_chroot_with_retry "pkgconf"
install_pacman_chroot_with_retry "libx11"                       # slstatus
install_pacman_chroot_with_retry "xorg-xwayland"                # programas que aún son de X11
install_pacman_chroot_with_retry "xcb-util-wm"
install_pacman_chroot_with_retry "scenefx"                      # efectos de dwl-fx

# ── Programas de la sesión (todos pequeños) ────────────────────────────────────
install_pacman_chroot_with_retry "foot"                         # terminal
install_pacman_chroot_with_retry "wmenu"                        # lanzador de programas
install_pacman_chroot_with_retry "swaybg"                       # fondo de pantalla
install_pacman_chroot_with_retry "mako"                         # notificaciones
install_pacman_chroot_with_retry "swaylock"                     # bloqueo de pantalla
install_pacman_chroot_with_retry "swayidle"                     # bloquea al estar inactivo
install_pacman_chroot_with_retry "grim"                         # capturas
install_pacman_chroot_with_retry "slurp"                        # elegir la zona de la captura
install_pacman_chroot_with_retry "wl-clipboard"                 # portapapeles
install_pacman_chroot_with_retry "wlr-randr"                    # resolución y monitores
install_pacman_chroot_with_retry "brightnessctl"                # teclas de brillo
install_pacman_chroot_with_retry "polkit-gnome"                 # pide la contraseña de administrador
install_pacman_chroot_with_retry "xdg-desktop-portal-wlr"       # compartir pantalla
install_pacman_chroot_with_retry "xdg-user-dirs"
install_pacman_chroot_with_retry "ttf-jetbrains-mono-nerd"      # fuente de la barra y la terminal

# ── Explorador de archivos ─────────────────────────────────────────────────────
# rustyfiles, en tema oscuro. Si no se puede instalar (sin yay, sin red), se
# instala pcmanfm en su lugar.
instalar_explorador_rustyfiles

# ── Plantilla ──────────────────────────────────────────────────────────────────
echo -e "${CYAN}Copiando la plantilla de DWL...${NC}"
if ! unzip -o -q "$ARCRIS_CONFIG/dwl/dwl.zip" -d "/mnt/home/$USER/"; then
    error "No se pudo descomprimir la plantilla de DWL"
    _apuntar_fallido "plantilla de DWL (dwl.zip)"
fi

# Teclado elegido en el instalador
if [ -f "/mnt/home/$USER/.config/dwl/entorno" ]; then
    sed -i "s/^XKB_DEFAULT_LAYOUT=.*/XKB_DEFAULT_LAYOUT=${KEYBOARD_LAYOUT:-us}/" \
        "/mnt/home/$USER/.config/dwl/entorno"
fi

# Sin rustyfiles, el atajo del explorador abre pcmanfm
if [ ! -x /mnt/usr/bin/rustyfiles ] && [ -f "/mnt$DWL_SRC/dwl/config.def.h" ]; then
    sed -i 's/{ "rustyfiles", NULL }/{ "pcmanfm", NULL }/' "/mnt$DWL_SRC/dwl/config.def.h"
    sed -i 's/(rustyfiles)/(pcmanfm)/' "/mnt/home/$USER/.config/dwl/atajos.txt"
fi

propietario_usuario ".config"

# ── Compilar e instalar ────────────────────────────────────────────────────────
# Se compila como el usuario (los archivos quedan suyos y puede recompilar) y
# se instala como root en /usr/local/bin.
echo -e "${CYAN}Compilando DWL...${NC}"
if en_chroot "cd $DWL_SRC/dwl && sudo -u $USER make clean && sudo -u $USER make && make install"; then
    ok "dwl compilado e instalado"
else
    error "No se pudo compilar dwl: la sesión de DWL no arrancará"
    _apuntar_fallido "dwl (compilación de la plantilla)"
fi

# La variante con efectos es un extra: si no compila, se sigue con el dwl normal
if en_chroot "pacman -Q scenefx >/dev/null 2>&1"; then
    if en_chroot "cd $DWL_SRC/dwl && sudo -u $USER make dwl-fx && make install-fx"; then
        ok "dwl-fx (desenfoque y esquinas redondeadas) compilado e instalado"
    else
        aviso "No se pudo compilar dwl-fx: se usará el dwl normal, sin efectos"
    fi
fi

echo -e "${CYAN}Compilando slstatus (texto de la barra)...${NC}"
if en_chroot "cd $DWL_SRC/slstatus && sudo -u $USER make clean && sudo -u $USER make && make install"; then
    ok "slstatus compilado e instalado"
else
    # dwl-sesion pone la fecha por su cuenta si falta slstatus
    aviso "No se pudo compilar slstatus: la barra mostrará solo la fecha"
fi

copiar_fondo

# El archivo de sesión (/usr/share/wayland-sessions/dwl.desktop) lo instala
# «make install»: arranca /usr/local/bin/dwl-sesion.
if [ -x /mnt/usr/local/bin/dwl ] && [ -f /mnt/usr/share/wayland-sessions/dwl.desktop ]; then
    echo -e "${GREEN}DWL instalado correctamente!${NC}"
fi
