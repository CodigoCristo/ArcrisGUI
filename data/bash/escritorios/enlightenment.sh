# ================================================================================================
# escritorios/enlightenment.sh — Entorno de escritorio: Enlightenment
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="ENLIGHTENMENT").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando Enlightenment Desktop...${NC}"
install_pacman_chroot_with_retry "enlightenment"
install_pacman_chroot_with_retry "terminology"
install_pacman_chroot_with_retry "evisum"
install_pacman_chroot_with_retry "network-manager-applet"  # Si prefieres NetworkManager
install_pacman_chroot_with_retry "udisks2"               # Montaje automático de discos
install_pacman_chroot_with_retry "lightdm"           # Display Manager
install_pacman_chroot_with_retry "lightdm-slick-greeter"  # Greeter moderno
install_pacman_chroot_with_retry "lightdm-gtk-greeter-settings"  # Configurar greeter
install_pacman_chroot_with_retry "ephoto"            # Visor de imágenes EFL
install_pacman_chroot_with_retry "rage"              # Reproductor de video EFL (opcional)
install_pacman_chroot_with_retry "polkit-gnome"      # Autenticación gráfica
install_pacman_chroot_with_retry "gnome-keyring"
configurar_lightdm_slick
install_pacman_chroot_with_retry "accountsservice"
install_pacman_chroot_with_retry "mugshot"
chroot /mnt /bin/bash -c "systemctl enable lightdm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
