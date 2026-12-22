# ================================================================================================
# escritorios/budgie.sh — Entorno de escritorio: Budgie
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="BUDGIE").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando Budgie Desktop...${NC}"
install_pacman_chroot_with_retry "budgie-desktop"
install_pacman_chroot_with_retry "budgie-extras"
install_pacman_chroot_with_retry "budgie-desktop-view"
install_pacman_chroot_with_retry "budgie-backgrounds"
install_pacman_chroot_with_retry "network-manager-applet"
install_pacman_chroot_with_retry "materia-gtk-theme"
install_pacman_chroot_with_retry "papirus-icon-theme"
install_pacman_chroot_with_retry "nautilus"
install_pacman_chroot_with_retry "gvfs-goa"
install_pacman_chroot_with_retry "gnome-console"
install_pacman_chroot_with_retry "polkit-gnome"      # Autenticación gráfica
install_pacman_chroot_with_retry "gnome-keyring"
install_pacman_chroot_with_retry "loupe"
install_pacman_chroot_with_retry "showtime"
install_pacman_chroot_with_retry "papers"
install_pacman_chroot_with_retry "lightdm"
install_pacman_chroot_with_retry "lightdm-slick-greeter"
configurar_lightdm_slick
install_pacman_chroot_with_retry "accountsservice"
install_pacman_chroot_with_retry "mugshot"
chroot /mnt /bin/bash -c "systemctl enable lightdm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
