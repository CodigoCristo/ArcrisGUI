# ================================================================================================
# escritorios/wm/bspwm.sh — Gestor de ventanas: BSPWM
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="BSPWM").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando BSPWM Window Manager...${NC}"
install_pacman_chroot_with_retry "xorg-server" #necesarios para correr el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xorg-xinit" #necesarios para correr el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xorg-xauth" #necesarios para correr el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xorg-xrandr" #Configurar pantallas en tiempo real en el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xterm" #Terminal para el entorno gráfico Xorg.
install_pacman_chroot_with_retry "network-manager-applet" #Para gestionar conexiones de red desde la bandeja del sistema.
install_pacman_chroot_with_retry "rofi" #Lanzadores de aplicaciones. Rofi es más moderno y configurable.
install_pacman_chroot_with_retry "feh"                # Alternativa a nitrogen
install_pacman_chroot_with_retry "pavucontrol" #Control de volumen gráfico para PulseAudio/PipeWire.
install_pacman_chroot_with_retry "dunst" #Notificaciones en pantalla.
install_pacman_chroot_with_retry "lxappearance" #Para configurar temas GTK.
install_pacman_chroot_with_retry "xss-lock"           # Activador de bloqueo automático
install_pacman_chroot_with_retry "slock"              # Bloqueador de pantalla
install_pacman_chroot_with_retry "maim" #Captura de pantalla.
install_pacman_chroot_with_retry "xclip" #Copiar y pegar texto entre aplicaciones.
install_pacman_chroot_with_retry "arandr" #Configuración de monitores.
install_pacman_chroot_with_retry "polkit-gnome" #Para gestionar contraseñas de administración.
install_pacman_chroot_with_retry "unclutter" #Oculta el cursor tras inactividad.
echo -e "${CYAN}Instalando Terminales...${NC}"
install_pacman_chroot_with_retry "alacritty" #Emulador de terminal acelerado por GPU
echo -e "${CYAN}Instalando BSPWM Window Manager...${NC}"
install_pacman_chroot_with_retry "bspwm"
install_pacman_chroot_with_retry "sxhkd"
install_pacman_chroot_with_retry "slock"
install_pacman_chroot_with_retry "polybar"
# Crear configuración básica de bspwm
mkdir -p /mnt/home/$USER/.config/bspwm
mkdir -p /mnt/home/$USER/.config/sxhkd
mkdir -p /mnt/home/$USER/.config/polybar/
chroot /mnt /bin/bash -c "install -Dm755 /usr/share/doc/bspwm/examples/bspwmrc /home/$USER/.config/bspwm/bspwmrc"
chroot /mnt /bin/bash -c "install -Dm644 /usr/share/doc/bspwm/examples/sxhkdrc /home/$USER/.config/sxhkd/sxhkdrc"
chroot /mnt /bin/bash -c "install -Dm644 /etc/polybar/config.ini /home/$USER/.config/polybar/config.ini"
chroot /mnt /bin/bash -c "echo polybar >> /home/$USER/.config/bspwm/bspwmrc"
chroot /mnt /bin/bash -c "chown -R $USER:$USER /home/$USER/.config"
