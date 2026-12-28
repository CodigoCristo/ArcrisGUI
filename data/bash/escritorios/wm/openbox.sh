# ================================================================================================
# escritorios/wm/openbox.sh — Gestor de ventanas: Openbox
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="OPENBOX").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando Openbox Window Manager...${NC}"
install_pacman_chroot_with_retry "xorg-server" #necesarios para correr el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xorg-xinit" #necesarios para correr el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xorg-xauth" #necesarios para correr el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xorg-xrandr" #Configurar pantallas en tiempo real en el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xterm" #Terminal para el entorno gráfico Xorg.
install_pacman_chroot_with_retry "network-manager-applet" #Para gestionar conexiones de red desde la bandeja del sistema.
install_pacman_chroot_with_retry "openbox"
install_pacman_chroot_with_retry "lxappearance"
install_pacman_chroot_with_retry "obconf-qt"
install_pacman_chroot_with_retry "dmenu"
install_pacman_chroot_with_retry "xfce4-power-manager"
install_pacman_chroot_with_retry "volumeicon"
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
install_pacman_chroot_with_retry "lxinput"
install_pacman_chroot_with_retry "tint2"
install_yay_chroot_with_retry "obmenu-generator"
echo -e "${CYAN}Instalando Terminales...${NC}"
install_pacman_chroot_with_retry "alacritty" #Emulador de terminal acelerado por GPU
# Crear configuración básica de openbox
mkdir -p /mnt/home/$USER/.config/openbox
chroot /mnt /bin/bash -c "obmenu-generator -i -p"
chroot /mnt /bin/bash -c "cp -a /etc/xdg/openbox /home/$USER/.config/"
chroot /mnt /bin/bash -c "chown -R $USER:$USER /home/$USER/.config"
