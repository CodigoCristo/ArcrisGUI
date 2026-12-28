# ================================================================================================
# escritorios/wm/qtile.sh — Gestor de ventanas: Qtile
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="QTITLE").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando Qtile Window Manager...${NC}"
# Base Xorg
install_pacman_chroot_with_retry "xorg-server"        # Servidor gráfico Xorg
install_pacman_chroot_with_retry "xorg-xinit"         # Iniciar sesión X11
install_pacman_chroot_with_retry "xorg-xauth"         # Autenticación X11
install_pacman_chroot_with_retry "xorg-xrandr"        # Configurar pantallas

# Qtile y dependencias Python
install_pacman_chroot_with_retry "qtile"              # Window Manager
install_pacman_chroot_with_retry "python-psutil"      # Widgets de sistema (CPU, RAM)
install_pacman_chroot_with_retry "python-dbus-next"   # Notificaciones
install_pacman_chroot_with_retry "python-iwlib"       # Widget WiFi (opcional)
install_pacman_chroot_with_retry "feh"                # Alternativa a nitrogen

# Lanzadores y utilidades
install_pacman_chroot_with_retry "rofi"               # Lanzador de aplicaciones
install_pacman_chroot_with_retry "dunst"              # Notificaciones
install_pacman_chroot_with_retry "maim"               # Capturas de pantalla
install_pacman_chroot_with_retry "xclip"              # Portapapeles

# Apariencia y configuración
install_pacman_chroot_with_retry "lxappearance"       # Temas GTK
install_pacman_chroot_with_retry "arandr"             # Configuración de monitores gráfica

# Sistema y seguridad
install_pacman_chroot_with_retry "network-manager-applet"  # Applet de red
install_pacman_chroot_with_retry "pavucontrol"        # Control de volumen
install_pacman_chroot_with_retry "polkit-gnome"       # Autenticación gráfica
install_pacman_chroot_with_retry "xss-lock"           # Activador de bloqueo automático
install_pacman_chroot_with_retry "slock"              # Bloqueador de pantalla
install_pacman_chroot_with_retry "unclutter"          # Ocultar cursor inactivo

echo -e "${CYAN}Instalando Terminales...${NC}"
install_pacman_chroot_with_retry "xterm"              # Terminal básica
install_pacman_chroot_with_retry "alacritty"          # Terminal moderna
# Crear configuración básica de qtile
mkdir -p /mnt/home/$USER/.config/qtile
chroot /mnt /bin/bash -c "chown -R $USER:$USER /home/$USER/.config"
