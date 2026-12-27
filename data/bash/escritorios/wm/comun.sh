# ================================================================================================
# escritorios/wm/comun.sh — Lo que comparten los gestores de ventanas
# ================================================================================================
# Solo define funciones; no hace nada al cargarse. Lo carga pasos/07-escritorio.sh.

# Base común a todos los gestores de ventanas: X.org, terminal y explorador de
# reserva, temas y el gestor de inicio Ly.
#
# No todos necesitan todas las piezas. Los que ya traen su terminal y su
# explorador (DWL: foot y rustyfiles; DWM: st y rustyfiles; Mist: kitty y Mist
# Archivos) no llevan los de reserva, y DWL y Mist, que son de Wayland y traen
# lo suyo, tampoco el servidor X.org:
#
#                  X.org   xterm   pcmanfm y miniaturas
#   DWL             no      no      no
#   MIST            no      no      no
#   DWM             sí      no      no
#   los demás       sí      sí      sí
#
# El tema de Ly lo pone después configurar_gestor_inicio (escritorios/comun.sh).
instalar_base_wm() {
    local con_xorg=si con_xterm=si con_pcmanfm=si
    case "$WINDOW_MANAGER" in
        "DWL" | "MIST") con_xorg=no; con_xterm=no; con_pcmanfm=no ;;
        "DWM") con_xterm=no; con_pcmanfm=no ;;
    esac

    echo -e "${GREEN}Instalando gestor de ventanas: $WINDOW_MANAGER${NC}"

    if [ "$con_xorg" = si ]; then
        echo -e "${CYAN}Instalando servidor X.org...${NC}"
        install_pacman_chroot_with_retry "xorg-server" #necesarios para correr el entorno gráfico Xorg.
        install_pacman_chroot_with_retry "xorg-xinit" #necesarios para correr el entorno gráfico Xorg.
        install_pacman_chroot_with_retry "xorg-xauth" #necesarios para correr el entorno gráfico Xorg.
        install_pacman_chroot_with_retry "xorg-xrandr" #Configurar pantallas en tiempo real en el entorno gráfico Xorg.
    fi
    if [ "$con_xterm" = si ]; then
        install_pacman_chroot_with_retry "xterm" #Terminal para el entorno gráfico Xorg.
    fi
    if [ "$con_pcmanfm" = si ]; then
        install_pacman_chroot_with_retry "pcmanfm"
        # Miniaturas de imágenes, videos y documentos en el explorador
        install_pacman_chroot_with_retry "tumbler"
        install_pacman_chroot_with_retry "ffmpegthumbnailer"
        install_pacman_chroot_with_retry "libgsf"
    fi

    echo -e "${CYAN}Instalando dependencias base...${NC}"
    install_pacman_chroot_with_retry "gvfs"               # papelera y unidades en el explorador
    install_pacman_chroot_with_retry "lm_sensors"
    install_pacman_chroot_with_retry "freetype2"
    install_pacman_chroot_with_retry "gdk-pixbuf2"
    install_pacman_chroot_with_retry "fontconfig"
    install_pacman_chroot_with_retry "gnome-keyring"
    install_pacman_chroot_with_retry "gnome-themes-extra"
    install_pacman_chroot_with_retry "adwaita-icon-theme"
    install_pacman_chroot_with_retry "brightnessctl"

    # Instalar Ly display manager
    echo -e "${CYAN}Instalando Ly display manager...${NC}"
    install_yay_chroot_with_retry "ly"
    chroot /mnt /bin/bash -c "systemctl enable ly@tty1.service" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
}

# Explorador de archivos rustyfiles (está en AUR), en tema oscuro.
# Si no se puede instalar (sin yay, sin red), se instala pcmanfm en su lugar.
# Devuelve 0 si rustyfiles quedó instalado y 1 si quedó pcmanfm.
instalar_explorador_rustyfiles() {
    local conf="/mnt/home/$USER/.config/rustyfiles/settings.toml"

    install_yay_chroot_with_retry "rustyfiles-bin"
    if [ ! -x /mnt/usr/bin/rustyfiles ]; then
        aviso "rustyfiles no quedó instalado: el explorador de archivos será pcmanfm"
        install_pacman_chroot_with_retry "pcmanfm"
        return 1
    fi

    # Por defecto sigue el tema «del sistema», que sin un escritorio completo
    # es el claro. La plantilla del gestor de ventanas puede traer su archivo.
    if [ ! -f "$conf" ]; then
        mkdir -p "$(dirname "$conf")"
        printf 'backdrop = "solid"\ntheme = "dark"\n' > "$conf"
    fi
    return 0
}

# Ajuste automático de la pantalla en X.org (config/xorg/arcris-pantalla-auto).
# En una máquina virtual pone 1920x1080 al empezar y después sigue el tamaño de
# la ventana; en un equipo real enciende el monitor que se enchufe después.
# Solo se instala: lo lanza el autostart de cada gestor de ventanas.
instalar_pantalla_auto() {
    if install -Dm755 "$ARCRIS_CONFIG/xorg/arcris-pantalla-auto" /mnt/usr/local/bin/arcris-pantalla-auto; then
        ok "Ajuste automático de pantalla instalado (arcris-pantalla-auto)"
    else
        aviso "No se pudo instalar arcris-pantalla-auto: la pantalla no se ajustará sola"
    fi
}

# Configuración de la terminal Kitty para el usuario (config/kitty/kitty.conf).
# Si la plantilla del gestor de ventanas ya trajo la suya (DWM), se respeta.
configurar_kitty() {
    # Solo si kitty está instalado: no todos los gestores de ventanas lo traen
    [ -x /mnt/usr/bin/kitty ] || return 0
    if [ -f "/mnt/home/$USER/.config/kitty/kitty.conf" ]; then
        info "Kitty ya tiene la configuración de la plantilla"
        return 0
    fi
    info "Configurando terminales..."
    mkdir -p "/mnt/home/$USER/.config/kitty"
    cp "$ARCRIS_CONFIG/kitty/kitty.conf" "/mnt/home/$USER/.config/kitty/kitty.conf"
    propietario_usuario ".config/kitty"
}

# Crea el archivo de sesión (.desktop) del gestor de ventanas elegido, para que
# el gestor de inicio lo muestre en su lista.
crear_sesion_wm() {
    info "Creando la sesión de $WINDOW_MANAGER para el gestor de inicio..."
    mkdir -p /mnt/usr/share/xsessions
    mkdir -p /mnt/usr/share/wayland-sessions

    case "$WINDOW_MANAGER" in
        "I3WM"|"I3")
            cat > /mnt/usr/share/xsessions/i3.desktop << EOF
[Desktop Entry]
Name=i3
Comment=improved dynamic tiling window manager
Exec=i3
TryExec=i3
Type=Application
X-LightDM-DesktopName=i3
DesktopNames=i3
Keywords=tiling;wm;windowmanager;window;manager;
EOF
            ;;
        "AWESOME")
            cat > /mnt/usr/share/xsessions/awesome.desktop << EOF
[Desktop Entry]
Name=awesome
Comment=Highly configurable framework window manager
Exec=awesome
TryExec=awesome
Type=Application
X-LightDM-DesktopName=awesome
DesktopNames=awesome
Keywords=tiling;wm;windowmanager;window;manager;
EOF
            ;;
        "BSPWM")
            cat > /mnt/usr/share/xsessions/bspwm.desktop << EOF
[Desktop Entry]
Name=bspwm
Comment=Binary space partitioning window manager
Exec=bspwm
TryExec=bspwm
Type=Application
X-LightDM-DesktopName=bspwm
DesktopNames=bspwm
Keywords=tiling;wm;windowmanager;window;manager;
EOF
            ;;
        "DWM")
            cat > /mnt/usr/share/xsessions/dwm.desktop << EOF
[Desktop Entry]
Name=dwm
Comment=Dynamic window manager
Exec=dwm
TryExec=dwm
Type=Application
X-LightDM-DesktopName=dwm
DesktopNames=dwm
Keywords=tiling;wm;windowmanager;window;manager;
EOF
            ;;
        "NIRI")
            cat > /mnt/usr/share/wayland-sessions/niri.desktop << EOF
[Desktop Entry]
Name=Niri
Comment=A scrollable tiling Wayland compositor
Exec=niri-session
Type=Application
EOF
            ;;
        "MIST")
            # Solo si Mist quedó instalado: mist-sesion lo pone escritorios/wm/mist.sh
            if [ -x /mnt/usr/local/bin/mist-sesion ]; then
                cat > /mnt/usr/share/wayland-sessions/mist.desktop << EOF
[Desktop Entry]
Name=Mist
Comment=Mist desktop on its own compositor (mist-comp)
Comment[es]=Escritorio Mist con su propio compositor (mist-comp)
Exec=mist-sesion
TryExec=mist-sesion
Type=Application
DesktopNames=mist
EOF
            fi
            ;;
        "HYPRLAND")
            cat > /mnt/usr/share/wayland-sessions/hyprland.desktop << EOF
[Desktop Entry]
Name=Hyprland
Comment=An intelligent dynamic tiling Wayland compositor
Exec=Hyprland
Type=Application
EOF
            ;;
        "OPENBOX")
            cat > /mnt/usr/share/xsessions/openbox.desktop << EOF
[Desktop Entry]
Name=Openbox
Comment=A highly configurable, next generation window manager
Exec=openbox-session
TryExec=openbox
Type=Application
X-LightDM-DesktopName=Openbox
DesktopNames=Openbox
Keywords=wm;windowmanager;window;manager;
EOF
            ;;
        "QTITLE"|"QTILE")
            cat > /mnt/usr/share/xsessions/qtile.desktop << EOF
[Desktop Entry]
Name=Qtile
Comment=A full-featured, hackable tiling window manager written in Python
Exec=qtile start
TryExec=qtile
Type=Application
X-LightDM-DesktopName=Qtile
DesktopNames=Qtile
Keywords=tiling;wm;windowmanager;window;manager;
EOF
            ;;
        "SWAY")
            cat > /mnt/usr/share/wayland-sessions/sway.desktop << EOF
[Desktop Entry]
Name=Sway
Comment=An i3-compatible Wayland compositor
Exec=sway
Type=Application
EOF
            ;;
        "XMONAD")
            cat > /mnt/usr/share/xsessions/xmonad.desktop << EOF
[Desktop Entry]
Name=XMonad
Comment=Lightweight tiling window manager
Exec=xmonad
TryExec=xmonad
Type=Application
X-LightDM-DesktopName=XMonad
DesktopNames=XMonad
Keywords=tiling;wm;windowmanager;window;manager;
EOF
            ;;
    esac
}
