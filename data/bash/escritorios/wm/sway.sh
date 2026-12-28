# ================================================================================================
# escritorios/wm/sway.sh — Gestor de ventanas: Sway
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="SWAY").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando Sway Window Manager...${NC}"
# Base Wayland
install_pacman_chroot_with_retry "wayland"                      # Protocolo de servidor de display moderno (reemplazo de X11)
install_pacman_chroot_with_retry "wlr-randr"                    # Gestor de pantallas para Wayland
install_pacman_chroot_with_retry "xorg-xwayland"      # Compatibilidad con apps X11

# Sway y componentes principales
install_pacman_chroot_with_retry "sway"               # Window Manager
install_pacman_chroot_with_retry "swaybg"             # Fondos de pantalla
install_pacman_chroot_with_retry "swaylock"           # Bloqueador de pantalla
install_pacman_chroot_with_retry "swayidle"           # Gestión de inactividad

# Portales XDG
install_pacman_chroot_with_retry "xdg-desktop-portal-wlr"  # Portal para screensharing
install_pacman_chroot_with_retry "xdg-desktop-portal-gtk"  # Portal GTK

# Barra y menús
install_pacman_chroot_with_retry "waybar"             # Barra de estado
install_pacman_chroot_with_retry "wofi"               # Lanzador de aplicaciones (más completo que wmenu)
install_pacman_chroot_with_retry "wmenu"              # Lanzador minimalista

# Capturas de pantalla
install_pacman_chroot_with_retry "grim"               # Capturas de pantalla
install_pacman_chroot_with_retry "slurp"              # Seleccionar región de pantalla

# Portapapeles
install_pacman_chroot_with_retry "wl-clipboard"       # Portapapeles Wayland
install_pacman_chroot_with_retry "cliphist"           # Historial de portapapeles

# Notificaciones
install_pacman_chroot_with_retry "mako"               # Notificaciones para Wayland
install_pacman_chroot_with_retry "libnotify"          # Soporte de notificaciones

# Sistema
install_pacman_chroot_with_retry "pavucontrol"        # Control de volumen
install_pacman_chroot_with_retry "brightnessctl"      # Control de brillo
install_pacman_chroot_with_retry "polkit-gnome"       # Autenticación gráfica
install_pacman_chroot_with_retry "network-manager-applet"  # Applet de red

# Apariencia
install_pacman_chroot_with_retry "nwg-look"           # Configurar temas GTK en Wayland
install_pacman_chroot_with_retry "qt5-wayland"        # Soporte Qt5
install_pacman_chroot_with_retry "qt6-wayland"        # Soporte Qt6

# Utilidades
install_yay_chroot_with_retry "wdisplays"             # Gestor gráfico de resolución y monitores Wayland
install_pacman_chroot_with_retry "foot"               # Terminal nativa Wayland (ligera)

# Aplicaciones básicas
install_pacman_chroot_with_retry "kitty"              # Terminal moderna con buen soporte Wayland
# Crear configuración básica de sway
mkdir -p /mnt/home/$USER/.config/sway
chroot /mnt /bin/bash -c "install -Dm644 /etc/sway/config /home/$USER/.config/sway/config"
chroot /mnt /bin/bash -c "chown -R $USER:$USER /home/$USER/.config"
