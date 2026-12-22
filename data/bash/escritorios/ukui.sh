# ================================================================================================
# escritorios/ukui.sh — Entorno de escritorio: UKUI
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="UKUI").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando UKUI Desktop...${NC}"
install_pacman_chroot_with_retry "ukui"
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
