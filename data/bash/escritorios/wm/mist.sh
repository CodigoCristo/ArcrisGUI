# ================================================================================================
# escritorios/wm/mist.sh — Escritorio Mist (Wayland): https://github.com/wiktor-jozwiak/mist
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="MIST").
#
# Mist es un escritorio completo: su propio compositor (mist-comp) y una interfaz
# (barra, dock, isla, tarjetas, lanzador, Ajustes, explorador, reproductor y diez
# aplicaciones pequeñas). No necesita Hyprland. Necesita aceleración gráfica: sin
# ella funciona, pero el fondo animado lo dibuja el procesador.
#
# No está en los repositorios ni en AUR. Se instala la versión publicada por su
# autor (programas ya compilados), tal como hace su propio actualizador:
#
#   ~/.local/bin/                 mist-comp, mist-ui, mist-ui-bin, mist-wall-bin, mistd, mist-try
#   ~/.local/share/mist/shell/    scripts, sombreadores, iconos y traducciones
#
# Al quedar así, «Ajustes → Actualizaciones» de Mist puede actualizarlo después
# sin contraseña de administrador.
#
# La descarga se comprueba con la suma SHA-256 apuntada aquí abajo: si el archivo
# no es exactamente el que se probó, no se instala. Para subir de versión hay que
# cambiar las dos líneas (la suma está en la página de la versión, archivo .sha256)
# y volver a probar los archivos de config/mist/.
#
# Sin internet: si existe config/mist/mist-vVERSION-x86_64.tar.gz dentro del
# instalador, se usa ese archivo y no se descarga nada.
#
# Lo que pone Arcris además (config/mist/):
#   mist-sesion      /usr/local/bin   arranca la sesión (la versión publicada no trae script de sesión)
#   mist-pantallas   /usr/local/bin   «Pantallas»: resolución, escala y posición de los monitores
#   kitty-alacritty  /usr/local/share/arcris-mist   Mist pide «kitty» por su nombre: abre Alacritty en su lugar
#   comp.conf        ~/.config/mist   teclado, entorno, programas de inicio y atajos
#   apps.json        ~/.config/mist   aplicaciones fijadas en el dock
#   mist-portals.conf                 capturas, compartir pantalla y diálogos de archivos

MIST_VERSION="0.6.1"
MIST_SHA256="752a49231b57c29ab89b2f2f047b618adb528b2deda3b2032b051f16ef8bda77"

MIST_PAQUETE="mist-v${MIST_VERSION}-x86_64"
MIST_URL="https://github.com/wiktor-jozwiak/mist/releases/download/v${MIST_VERSION}/${MIST_PAQUETE}.tar.gz"
MIST_HOME="/mnt/home/$USER"

echo -e "${YELLOW}Instalando dependencias de Mist...${NC}"
# ── Lo que necesitan los programas de Mist para arrancar ───────────────────────
install_pacman_chroot_with_retry "wayland"
install_pacman_chroot_with_retry "libxkbcommon"
install_pacman_chroot_with_retry "mesa"
install_pacman_chroot_with_retry "pam"                          # pantalla de bloqueo
install_pacman_chroot_with_retry "libinput"                     # teclado, ratón y panel táctil
install_pacman_chroot_with_retry "seatd"                        # libseat: acceso a la pantalla sin ser root
install_pacman_chroot_with_retry "libdrm"
install_pacman_chroot_with_retry "polkit"                       # Mist es quien pide la contraseña de administrador
install_pacman_chroot_with_retry "libpulse"                     # pactl: Mist sigue el sonido con él
install_pacman_chroot_with_retry "wireplumber"                  # wpctl: teclas de volumen
install_pacman_chroot_with_retry "wl-clipboard"                 # portapapeles
install_pacman_chroot_with_retry "grim"                         # capturas
install_pacman_chroot_with_retry "slurp"                        # elegir la zona de la captura
install_pacman_chroot_with_retry "jq"                           # lo usan los scripts de captura y grabación
install_pacman_chroot_with_retry "libnotify"                    # notify-send
install_pacman_chroot_with_retry "xdg-utils"
install_pacman_chroot_with_retry "xdg-user-dirs"

# ── Tipografías ────────────────────────────────────────────────────────────────
# Mist está dibujado para SF Pro, que no se puede distribuir: usa Inter y, si no, Noto.
install_pacman_chroot_with_retry "inter-font"
install_pacman_chroot_with_retry "noto-fonts"
install_pacman_chroot_with_retry "noto-fonts-emoji"             # selector de emojis

# ── Funciones que Mist activa solo si encuentra el programa ────────────────────
install_pacman_chroot_with_retry "xorg-xwayland"                # programas que aún son de X11
install_pacman_chroot_with_retry "xorg-xhost"                   # programas gráficos de administrador (pkexec)
install_pacman_chroot_with_retry "xdg-desktop-portal-hyprland"  # capturas y compartir pantalla desde el navegador
install_pacman_chroot_with_retry "xdg-desktop-portal-gtk"       # resto de diálogos
install_pacman_chroot_with_retry "alacritty"                    # terminal (Super+Intro, la desplegable y «Abrir terminal aquí»)
install_pacman_chroot_with_retry "mpv"                          # Mist Player (usa libmpv)
install_pacman_chroot_with_retry "poppler"                      # PDF en Mist Documentos
install_pacman_chroot_with_retry "ffmpeg"                       # cámara (Mist Espejo) y grabación
install_pacman_chroot_with_retry "udisks2"                      # memorias USB en Mist Archivos
install_pacman_chroot_with_retry "wf-recorder"                  # grabar la pantalla (Super+Mayús+R)
install_pacman_chroot_with_retry "hyprpicker"                   # cuentagotas de color (Super+P)
install_pacman_chroot_with_retry "tesseract"                    # texto de la pantalla (Super+Mayús+T)
install_pacman_chroot_with_retry "tesseract-data-spa"
install_pacman_chroot_with_retry "tesseract-data-eng"

# ── Pantallas ──────────────────────────────────────────────────────────────────
install_pacman_chroot_with_retry "wdisplays"                    # ventana para resolución, escala y posición
install_pacman_chroot_with_retry "wlr-randr"                    # lo mismo desde la terminal; lo usa mist-pantallas

# Mist maneja el sonido como lo hace PipeWire (pactl y wpctl). Con otro servidor
# de sonido arranca igual, pero sus controles de volumen pueden no responder.
if [ "$DRIVER_AUDIO" != "pipewire" ]; then
    aviso "Mist espera PipeWire para el sonido y se eligió «$DRIVER_AUDIO»: el volumen de Mist puede no funcionar"
fi

# ── Mist ───────────────────────────────────────────────────────────────────────
MIST_TMP="$(mktemp -d /mnt/var/tmp/arcris-mist.XXXXXX)"
MIST_TAR="$MIST_TMP/$MIST_PAQUETE.tar.gz"

_mist_descargar() {
    curl -fL --retry 2 --connect-timeout 15 --speed-limit 1000 --speed-time 30 -o "$MIST_TAR" "$MIST_URL"
}

# Comprueba que el archivo es exactamente el que se probó con este instalador
_mist_suma_correcta() {
    [ -f "$MIST_TAR" ] && [ "$(sha256sum "$MIST_TAR" | cut -d' ' -f1)" = "$MIST_SHA256" ]
}

mist_instalado=no
if [ -f "$ARCRIS_CONFIG/mist/$MIST_PAQUETE.tar.gz" ]; then
    info "Mist $MIST_VERSION: se usa el archivo que trae el instalador"
    cp "$ARCRIS_CONFIG/mist/$MIST_PAQUETE.tar.gz" "$MIST_TAR"
else
    info "Descargando Mist $MIST_VERSION..."
    _reintentar "descarga de Mist $MIST_VERSION" "" _mist_descargar
fi

if ! _mist_suma_correcta; then
    error "Mist $MIST_VERSION no se pudo descargar, o el archivo no coincide con su suma SHA-256: no se instala"
    _apuntar_fallido "Mist $MIST_VERSION (descarga o comprobación)"
elif ! tar -xzf "$MIST_TAR" -C "$MIST_TMP" --no-same-owner \
     || [ ! -x "$MIST_TMP/$MIST_PAQUETE/bin/mist-comp" ] \
     || [ ! -d "$MIST_TMP/$MIST_PAQUETE/share/mist/native/assets" ]; then
    error "El archivo de Mist $MIST_VERSION está incompleto: no se instala"
    _apuntar_fallido "Mist $MIST_VERSION (archivo incompleto)"
else
    mkdir -p "$MIST_HOME/.local/bin" "$MIST_HOME/.local/share/mist"
    for programa in mist-comp mist-ui mist-ui-bin mist-wall-bin mistd mist-try; do
        install -m 755 "$MIST_TMP/$MIST_PAQUETE/bin/$programa" "$MIST_HOME/.local/bin/$programa"
    done
    # «shell» es el nombre que busca Mist (y su actualizador) para sus archivos
    rm -rf "$MIST_HOME/.local/share/mist/shell"
    cp -r "$MIST_TMP/$MIST_PAQUETE/share/mist" "$MIST_HOME/.local/share/mist/shell"
    mist_instalado=si
fi
rm -rf "$MIST_TMP"

if [ "$mist_instalado" = si ]; then
    # ── Sesión y herramienta de pantallas (de todo el sistema) ─────────────────
    install -Dm755 "$ARCRIS_CONFIG/mist/mist-sesion"    /mnt/usr/local/bin/mist-sesion
    install -Dm755 "$ARCRIS_CONFIG/mist/mist-pantallas" /mnt/usr/local/bin/mist-pantallas
    install -Dm644 "$ARCRIS_CONFIG/mist/mist-portals.conf" /mnt/usr/local/share/arcris-mist/mist-portals.conf
    install -Dm755 "$ARCRIS_CONFIG/mist/kitty-alacritty"   /mnt/usr/local/share/arcris-mist/kitty-alacritty
    install -Dm644 "$ARCRIS_CONFIG/mist/arcris-mist-pantallas.desktop" \
        /mnt/usr/local/share/applications/arcris-mist-pantallas.desktop

    # ── Configuración del usuario ──────────────────────────────────────────────
    mkdir -p "$MIST_HOME/.config/mist"
    cp "$ARCRIS_CONFIG/mist/comp.conf" "$MIST_HOME/.config/mist/comp.conf"
    cp "$ARCRIS_CONFIG/mist/apps.json" "$MIST_HOME/.config/mist/apps.json"

    # Teclado elegido en el instalador
    sed -i "s/^keyboard .*/keyboard ${KEYBOARD_LAYOUT:-us}/" "$MIST_HOME/.config/mist/comp.conf"

    # Con una gráfica NVIDIA como única gráfica y su driver propietario, los
    # programas tienen que saber que el OpenGL y el vídeo son los de NVIDIA.
    # (En un portátil con Intel o AMD + NVIDIA la pantalla la lleva la integrada.)
    if [[ "$DRIVER_VIDEO" == nvidia* ]] && [ "${HAY_NVIDIA:-no}" = yes ] \
       && [ "${HAY_INTEL:-no}" = no ] && [ "${HAY_AMD:-no}" = no ]; then
        cat >> "$MIST_HOME/.config/mist/comp.conf" << 'EOF'
# ── NVIDIA (lo añade el instalador: es la única gráfica y usa su driver) ──────
env __GLX_VENDOR_LIBRARY_NAME nvidia
env LIBVA_DRIVER_NAME nvidia
env NVD_BACKEND direct
env MOZ_DISABLE_RDD_SANDBOX 1
env __GL_GSYNC_ALLOWED 1
EOF
        info "Mist: variables de entorno de NVIDIA añadidas a comp.conf"
    fi

    # Las ventanas GTK (Pantallas, diálogos, navegador) en oscuro, a juego con
    # Mist. De aquí lee también Mist el tema de iconos. Si ya hay un archivo, se respeta.
    for gtk in gtk-3.0 gtk-4.0; do
        if [ ! -f "$MIST_HOME/.config/$gtk/settings.ini" ]; then
            mkdir -p "$MIST_HOME/.config/$gtk"
            printf '[Settings]\ngtk-application-prefer-dark-theme=1\ngtk-icon-theme-name=Adwaita\n' \
                > "$MIST_HOME/.config/$gtk/settings.ini"
        fi
    done

    propietario_usuario ".local"
    propietario_usuario ".config"

    # Lanzadores e iconos de las aplicaciones de Mist (Archivos, Ajustes, Reproductor…)
    if en_chroot "su - $USER -c 'MIST_BIN_DIR=\$HOME/.local/bin sh \$HOME/.local/share/mist/shell/scripts/launchers.sh'"; then
        ok "Aplicaciones de Mist añadidas al menú"
    else
        aviso "No se pudieron crear los lanzadores de las aplicaciones de Mist"
    fi

    copiar_fondo

    if [ -x "$MIST_HOME/.local/bin/mist-comp" ] && [ -x /mnt/usr/local/bin/mist-sesion ]; then
        echo -e "${GREEN}Mist $MIST_VERSION instalado correctamente!${NC}"
    fi
fi
