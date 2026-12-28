# ================================================================================================
# escritorios/xfce4.sh — Entorno de escritorio: XFCE4
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="XFCE4").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando XFCE4 Desktop...${NC}"
# Soporte Xorg
install_pacman_chroot_with_retry "xorg-server"
install_pacman_chroot_with_retry "xorg-xinit"
install_pacman_chroot_with_retry "xorg-xauth"
install_pacman_chroot_with_retry "xf86-input-libinput"
install_pacman_chroot_with_retry "xfce4"
install_pacman_chroot_with_retry "xfce4-goodies"
install_pacman_chroot_with_retry "network-manager-applet"
install_pacman_chroot_with_retry "loupe"
install_pacman_chroot_with_retry "showtime"
install_pacman_chroot_with_retry "papers"
install_pacman_chroot_with_retry "pavucontrol"
install_pacman_chroot_with_retry "polkit-gnome"          # Autenticación
install_pacman_chroot_with_retry "gnome-keyring"
install_pacman_chroot_with_retry "light-locker"
install_pacman_chroot_with_retry "xfce4-screensaver"
# Soporte Wayland
install_pacman_chroot_with_retry "wayland"
install_pacman_chroot_with_retry "labwc"
install_pacman_chroot_with_retry "xdg-desktop-portal"
install_pacman_chroot_with_retry "xdg-desktop-portal-wlr"
# lightdm
install_pacman_chroot_with_retry "lightdm"
install_pacman_chroot_with_retry "lightdm-slick-greeter"
configurar_lightdm_slick
install_pacman_chroot_with_retry "accountsservice"
install_pacman_chroot_with_retry "mugshot"
chroot /mnt /bin/bash -c "systemctl enable lightdm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
