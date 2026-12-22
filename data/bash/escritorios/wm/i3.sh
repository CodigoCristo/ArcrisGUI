# ================================================================================================
# escritorios/wm/i3.sh — Gestor de ventanas: i3
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="I3WM").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando Extras de i3 Window Manager...${NC}"
install_pacman_chroot_with_retry "network-manager-applet" #Para gestionar conexiones de red desde la bandeja del sistema.
install_pacman_chroot_with_retry "rofi" #Lanzadores de aplicaciones. Rofi es más moderno y configurable.
install_pacman_chroot_with_retry "feh"          # Alternativa a nitrogen
install_pacman_chroot_with_retry "pavucontrol"  #Control de volumen gráfico para PulseAudio/PipeWire.
install_pacman_chroot_with_retry "dunst"        #Notificaciones en pantalla.
install_pacman_chroot_with_retry "libnotify"    #Notificaciones en pantalla.
install_pacman_chroot_with_retry "lxappearance" #Para configurar temas GTK.
install_pacman_chroot_with_retry "xss-lock"           # Activador de bloqueo automático
install_pacman_chroot_with_retry "maim" #Captura de pantalla.
install_pacman_chroot_with_retry "xclip" #Copiar y pegar texto entre aplicaciones.
install_pacman_chroot_with_retry "arandr" #Configuración de monitores.
install_pacman_chroot_with_retry "polkit-gnome" #Para gestionar contraseñas de administración.
install_pacman_chroot_with_retry "unclutter" #Oculta el cursor tras inactividad.
echo -e "${CYAN}Instalando Terminales...${NC}"
install_pacman_chroot_with_retry "alacritty" #Emulador de terminal acelerado por GPU
echo -e "${CYAN}Instalando i3 Window Manager...${NC}"
install_pacman_chroot_with_retry "i3-wm"
install_pacman_chroot_with_retry "i3status-rust"
install_yay_chroot_with_retry "betterlockscreen"
install_pacman_chroot_with_retry "picom"
install_pacman_chroot_with_retry "bc"
install_pacman_chroot_with_retry "xdotool"
install_pacman_chroot_with_retry "alsa-utils"
install_yay_chroot_with_retry "ttf-noto-emoji-monochrome"
# Crear configuración básica de i3
mkdir -p /mnt/home/$USER/.config/i3
# Crear configuración de I3wm
echo "Copiando configuracion de I3wm..."
cp "$ARCRIS_CONFIG"/i3/atajos.txt "/mnt/home/$USER/atajos.txt"
cp "$ARCRIS_CONFIG"/i3/i3-config.zip /mnt/home/$USER/.config/
unzip /mnt/home/$USER/.config/i3-config.zip -d /mnt/home/$USER/.config/
sudo cp -rT /mnt/home/$USER/.config/i3-config/ /mnt/home/$USER/.config/
rm /mnt/home/$USER/.config/i3-config.zip
rm -rf /mnt/home/$USER/.config/i3-config
chroot /mnt /bin/bash -c "chmod +x /home/$USER/.config/i3/powermenu.sh"
chroot /mnt /bin/bash -c "chmod +x /home/$USER/.config/i3status-rust/mem.sh"
chroot /mnt /bin/bash -c "betterlockscreen -u /usr/share/pixmaps/backgroundarch.jpg"
chroot /mnt /bin/bash -c "install -Dm644 /etc/i3status.conf /home/$USER/.config/i3status/config"
chroot /mnt /bin/bash -c "chown -R $USER:$USER /home/$USER/.config"
