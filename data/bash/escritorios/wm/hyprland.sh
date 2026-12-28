# ================================================================================================
# escritorios/wm/hyprland.sh — Gestor de ventanas: Hyprland
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="HYPRLAND").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando Hyprland Window Manager...${NC}"
install_pacman_chroot_with_retry "wayland"                      # Protocolo de servidor de display moderno (reemplazo de X11)
install_pacman_chroot_with_retry "wlr-randr"                    # Gestor de pantallas para Wayland
install_pacman_chroot_with_retry "xorg-xwayland"                # Compatibilidad con apps X11
install_pacman_chroot_with_retry "hyprland"                     # Compositor Wayland dinámico con animaciones y efectos
install_pacman_chroot_with_retry "hyprpaper"                    # Gestor de wallpapers para Hyprland
install_pacman_chroot_with_retry "hypridle"                     # Gestor de inactividad/idle para Hyprland
install_pacman_chroot_with_retry "hyprcursor"                   # Gestor de cursores para Hyprland
install_pacman_chroot_with_retry "hyprpolkitagent"              # Agente de autenticación PolicyKit para Hyprland
install_pacman_chroot_with_retry "hyprsunset"                   # Filtro de luz azul/ajuste de temperatura de color
install_pacman_chroot_with_retry "waybar"                       # Barra de estado personalizable para Wayland
install_pacman_chroot_with_retry "wofi"                         # Launcher de aplicaciones para Wayland (estilo rofi)
install_pacman_chroot_with_retry "nwg-displays"                 # Configurador gráfico de pantallas para Wayland
install_pacman_chroot_with_retry "xdg-desktop-portal-hyprland"  # Portal XDG específico para Hyprland (compartir pantalla, etc.)
install_pacman_chroot_with_retry "xdg-desktop-portal-gtk"       # Portal XDG con backend GTK (diálogos de archivos, etc.)
install_pacman_chroot_with_retry "wl-clipboard"                 # Utilidades de portapapeles para Wayland
install_pacman_chroot_with_retry "grim"                         # Captura de pantalla para Wayland
install_pacman_chroot_with_retry "slurp"                        # Selector de región de pantalla (usado con grim)
install_pacman_chroot_with_retry "qt5-wayland"                  # Soporte de Wayland para aplicaciones Qt5
install_pacman_chroot_with_retry "qt6-wayland"                  # Soporte de Wayland para aplicaciones Qt6
install_pacman_chroot_with_retry "kitty"                        # Emulador de terminal acelerado por GPU
install_pacman_chroot_with_retry "dunst"                        # Demonio de notificaciones ligero y personalizable
install_pacman_chroot_with_retry "nwg-look"                     # Configurador de temas GTK para Wayland
install_pacman_chroot_with_retry "xdg-utils"                    # Herramientas para integración de escritorio (abrir archivos, URLs)
install_pacman_chroot_with_retry "brightnessctl"                # Control de brillo de pantalla desde terminal
# Crear configuración básica de hyprland
mkdir -p /mnt/home/$USER/.config/hypr
chroot /mnt /bin/bash -c "install -Dm644 /usr/share/hypr/hyprland.conf /home/$USER/.config/hypr/hyprland.conf"
chroot /mnt /bin/bash -c "echo exec-once = waybar >> /home/$USER/.config/hypr/hyprland.conf"
chroot /mnt /bin/bash -c "echo exec-once = systemctl --user start hyprpolkitagent >> /home/$USER/.config/hypr/hyprland.conf"
# Distribución de teclado elegida en el instalador (hyprctl no funciona
# dentro de chroot porque Hyprland no está en marcha)
if grep -qE '^[[:space:]]*kb_layout[[:space:]]*=' /mnt/home/$USER/.config/hypr/hyprland.conf 2>/dev/null; then
    sed -i -E "s/^([[:space:]]*kb_layout[[:space:]]*=).*/\\1 $KEYBOARD_LAYOUT/" /mnt/home/$USER/.config/hypr/hyprland.conf
else
    printf '\ninput {\n    kb_layout = %s\n}\n' "$KEYBOARD_LAYOUT" >> /mnt/home/$USER/.config/hypr/hyprland.conf
fi
chroot /mnt /bin/bash -c "chown -R $USER:$USER /home/$USER/.config"
