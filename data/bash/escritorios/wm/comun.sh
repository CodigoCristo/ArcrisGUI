# ================================================================================================
# escritorios/wm/comun.sh — Lo que comparten los gestores de ventanas
# ================================================================================================
# Solo define funciones; no hace nada al cargarse. Lo carga pasos/07-escritorio.sh.

# Base común a todos los gestores de ventanas: X.org, gestor de archivos, temas y
# el gestor de inicio Ly.
instalar_base_wm() {
    echo -e "${GREEN}Instalando gestor de ventanas: $WINDOW_MANAGER${NC}"

    # Instalar X.org y dependencias base para gestores de ventanas
    echo -e "${CYAN}Instalando servidor X.org y dependencias base...${NC}"
    install_pacman_chroot_with_retry "xorg-server" #necesarios para correr el entorno gráfico Xorg.
    install_pacman_chroot_with_retry "xorg-xinit" #necesarios para correr el entorno gráfico Xorg.
    install_pacman_chroot_with_retry "xorg-xauth" #necesarios para correr el entorno gráfico Xorg.
    install_pacman_chroot_with_retry "xorg-xrandr" #Configurar pantallas en tiempo real en el entorno gráfico Xorg.
    install_pacman_chroot_with_retry "xterm" #Terminal para el entorno gráfico Xorg.
    install_pacman_chroot_with_retry "pcmanfm"
    install_pacman_chroot_with_retry "gvfs"
    install_pacman_chroot_with_retry "lm_sensors"
    install_pacman_chroot_with_retry "tumbler"
    install_pacman_chroot_with_retry "ffmpegthumbs"
    install_pacman_chroot_with_retry "ffmpegthumbnailer"
    install_pacman_chroot_with_retry "freetype2"
    install_pacman_chroot_with_retry "libgsf"
    install_pacman_chroot_with_retry "gdk-pixbuf2"
    install_pacman_chroot_with_retry "fontconfig"
    install_pacman_chroot_with_retry "gnome-keyring"
    install_pacman_chroot_with_retry "gnome-themes-extra"
    install_pacman_chroot_with_retry "adwaita-icon-theme"
    # Instalar Ly display manager
    echo -e "${CYAN}Instalando Ly display manager...${NC}"
    install_yay_chroot_with_retry "ly"
    install_pacman_chroot_with_retry "xorg-xauth"
    install_pacman_chroot_with_retry "brightnessctl"
    chroot /mnt /bin/bash -c "systemctl enable ly@tty1.service" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
}

# Configuración de la terminal Kitty para el usuario (config/kitty/kitty.conf).
configurar_kitty() {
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
