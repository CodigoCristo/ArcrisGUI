# ================================================================================================
# escritorios/wm/xmonad.sh — Gestor de ventanas: XMonad
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="XMONAD").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

# Copia la configuración de XMonad y XMobar al home del usuario.
guardar_configuraciones_xmonad() {
    echo "=== Configurando XMonad para Arch Linux ==="

    local user_home="/mnt/home/$USER"
    local xmonad_dir="$user_home/.config/xmonad"
    local xmobar_dir="$user_home/.config/xmobar"

    echo "Creando directorios de configuración..."
    mkdir -p "$xmonad_dir"
    mkdir -p "$xmobar_dir"

    echo "Creando configuración de XMonad..."
    cp "$ARCRIS_CONFIG/xmonad/xmonad.hs" "$xmonad_dir/xmonad.hs"

    echo "Creando configuración de XMobar..."
    cp "$ARCRIS_CONFIG/xmonad/xmobarrc" "$xmobar_dir/xmobarrc"

    echo "Creando archivo .xinitrc..."
    cp "$ARCRIS_CONFIG/xmonad/xinitrc" "$user_home/.xinitrc"
    chmod +x "$user_home/.xinitrc"

    # Los archivos se copiaron como root: pasan a ser del usuario
    echo "Ajustando permisos..."
    propietario_usuario ".config"
    propietario_usuario ".xinitrc"

    echo "=== Configuración de XMonad completada ==="
    echo ""
}

echo -e "${CYAN}Instalando XMonad Window Manager...${NC}"
# Base Xorg
install_pacman_chroot_with_retry "xorg-server"        # Servidor gráfico Xorg
install_pacman_chroot_with_retry "xorg-xinit"         # Iniciar sesión X11
install_pacman_chroot_with_retry "xorg-xauth"         # Autenticación X11
install_pacman_chroot_with_retry "xorg-xrandr"        # Configurar pantallas

# XMonad y herramientas Haskell
install_pacman_chroot_with_retry "xmonad"             # Window Manager
install_pacman_chroot_with_retry "xmonad-contrib"     # Extensiones y layouts adicionales
install_pacman_chroot_with_retry "xmobar"             # Barra de estado
install_pacman_chroot_with_retry "ghc"                # Compilador Haskell
install_pacman_chroot_with_retry "cabal-install"      # Gestor de paquetes Haskell

# Compositor y fondos
install_pacman_chroot_with_retry "feh"                # Alternativa a nitrogen

# Lanzadores y utilidades
install_pacman_chroot_with_retry "rofi"               # Lanzador de aplicaciones
install_pacman_chroot_with_retry "dmenu"              # Lanzador alternativo (más ligero)
install_pacman_chroot_with_retry "dunst"              # Notificaciones
install_pacman_chroot_with_retry "maim"               # Capturas de pantalla
install_pacman_chroot_with_retry "xclip"              # Portapapeles
install_pacman_chroot_with_retry "picom"
install_pacman_chroot_with_retry "numlockx"
install_pacman_chroot_with_retry "flameshot"


# Apariencia y configuración
install_pacman_chroot_with_retry "lxappearance"       # Temas GTK
install_pacman_chroot_with_retry "arandr"             # Configuración de monitores

# Sistema y seguridad
install_pacman_chroot_with_retry "network-manager-applet"  # Applet de red
install_pacman_chroot_with_retry "pavucontrol"        # Control de volumen
install_pacman_chroot_with_retry "polkit-gnome"       # Autenticación gráfica
install_pacman_chroot_with_retry "xss-lock"           # Activador de bloqueo automático
install_pacman_chroot_with_retry "slock"              # Bloqueador de pantalla
install_pacman_chroot_with_retry "unclutter"          # Ocultar cursor inactivo

# Bandeja del sistema
#install_pacman_chroot_with_retry "trayer"             # Bandeja del sistema (si no usas xmobar con tray)
install_pacman_chroot_with_retry "stalonetray"        # Alternativa a trayer

# Aplicaciones básicas
install_pacman_chroot_with_retry "xterm"              # Terminal básica
install_pacman_chroot_with_retry "alacritty"          # Terminal moderna
# Crear configuración básica de xmonad
mkdir -p /mnt/home/$USER/.config/xmonad
guardar_configuraciones_xmonad
chroot /mnt /bin/bash -c "sudo -u $USER xmonad --recompile /home/$USER/.config/xmonad/xmonad.hs"
chroot /mnt /bin/bash -c "chown -R $USER:$USER /home/$USER/.config"
