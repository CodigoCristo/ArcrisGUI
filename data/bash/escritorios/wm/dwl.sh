# ================================================================================================
# escritorios/wm/dwl.sh — Gestor de ventanas: DWL (Wayland)
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="DWL").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${YELLOW}Instalando dependencias de DWL...${NC}"
install_pacman_chroot_with_retry "wayland"                      # Protocolo de servidor de display moderno (reemplazo de X11)
install_pacman_chroot_with_retry "wlr-randr"                    # Gestor de pantallas para Wayland
install_pacman_chroot_with_retry "xorg-xwayland"                # Compatibilidad con apps X11
install_pacman_chroot_with_retry "wayland-protocols"
install_pacman_chroot_with_retry "xdg-desktop-portal-wlr"
install_pacman_chroot_with_retry "wlroots0.20"
install_pacman_chroot_with_retry "foot"
install_pacman_chroot_with_retry "dunst"
install_pacman_chroot_with_retry "swaylock"
install_pacman_chroot_with_retry "swayidle"
install_pacman_chroot_with_retry "brightnessctl"
install_pacman_chroot_with_retry "polkit-gnome"
install_pacman_chroot_with_retry "wmenu"
install_pacman_chroot_with_retry "wl-clipboard"
install_pacman_chroot_with_retry "grim"
install_pacman_chroot_with_retry "slurp"
install_pacman_chroot_with_retry "swaybg"
install_pacman_chroot_with_retry "ttf-jetbrains-mono-nerd"
install_pacman_chroot_with_retry "tllist"
install_pacman_chroot_with_retry "mako"
install_pacman_chroot_with_retry "jq"
install_pacman_chroot_with_retry "pixman"
install_pacman_chroot_with_retry "libxkbcommon-x11"
install_pacman_chroot_with_retry "libxkbcommon"
install_pacman_chroot_with_retry "wofi"
install_pacman_chroot_with_retry "fuzzel"
install_pacman_chroot_with_retry "libinput"
install_pacman_chroot_with_retry "pkg-config"
install_pacman_chroot_with_retry "fcft"
install_pacman_chroot_with_retry "kitty"
install_yay_chroot_with_retry "wdisplays"                       # Gestor gráfico de resolución y monitores Wayland
echo -e "${CYAN}Instalando DWL Wayland Compositor...${NC}"
install_yay_chroot_with_retry "dwl"

# Crear directorio temporal para compilación
chroot /mnt /bin/bash -c "mkdir -p /home/$USER/.config/src && chown $USER:$USER /home/$USER/.config/src"

# Compilar e instalar dwl
# https://github.com/yukiisen/waydots
chroot /mnt /bin/bash -c "cd /home/$USER/.config/src && sudo -u $USER git clone https://github.com/CodigoCristo/dwl"
chroot /mnt /bin/bash -c "cd /home/$USER/.config/src/dwl && sudo -u $USER make clean && sudo make install"

# Compilar e instalar slstatus
chroot /mnt /bin/bash -c "cd /home/$USER/.config/src && sudo -u $USER git clone https://git.suckless.org/slstatus"
chroot /mnt /bin/bash -c "cd /home/$USER/.config/src/slstatus && sudo -u $USER make clean && sudo make install"

# Mantener directorio src para futuras compilaciones y configuraciones personalizadas
# chroot /mnt /bin/bash -c "rm -rf /home/$USER/.config/src"

copiar_fondo

# Crear script start_dwl.sh en el home del usuario
echo -e "${YELLOW}Creando script de inicio start_dwl.sh...${NC}"
cat > /mnt/home/$USER/start_dwl.sh << EOF
#!/bin/sh

# Configurar teclado
export XKB_DEFAULT_LAYOUT=$KEYBOARD_LAYOUT

# Configurar pantalla con wlr-randr (ajusta según tu monitor)
# wlr-randr --output HDMI-A-1 --mode 1920x1080 --rate 60 &

# Iniciar dwl con slstatus
slstatus -s | dwl -s "sh -c 'swaybg -i /usr/share/pixmaps/backgroundarch.jpg &'"
EOF

# Dar permisos de ejecución al script
chmod +x /mnt/home/$USER/start_dwl.sh
chroot /mnt /bin/bash -c "chown $USER:$USER /home/$USER/start_dwl.sh"

# Crear/modificar el archivo dwl.desktop
echo -e "${YELLOW}Configurando dwl.desktop...${NC}"
mkdir -p /mnt/usr/share/wayland-sessions
cat > /mnt/usr/share/wayland-sessions/dwl.desktop << EOF
[Desktop Entry]
Name=dwl
Comment=dwl with slstatus
Exec=/home/$USER/start_dwl.sh
Type=Application
DesktopNames=dwl
EOF

echo -e "${GREEN}DWL instalado correctamente!${NC}"
