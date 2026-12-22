# ================================================================================================
# escritorios/lxde.sh — Entorno de escritorio: LXDE
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="LXDE").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando LXDE Desktop...${NC}"
install_pacman_chroot_with_retry "lxde"
install_yay_chroot_with_retry "lightdm"
install_yay_chroot_with_retry "lightdm-slick-greeter"
# Extras útiles
install_pacman_chroot_with_retry "udisks2"               # Montaje automático de discos
# install_pacman_chroot_with_retry "leafpad"               # Editor de texto simple
# Sistema
install_pacman_chroot_with_retry "network-manager-applet"  # Applet de red
install_pacman_chroot_with_retry "pavucontrol"           # Control de volumen

configurar_lightdm_slick
install_pacman_chroot_with_retry "accountsservice"
install_pacman_chroot_with_retry "mugshot"
chroot /mnt /bin/bash -c "systemctl enable lightdm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
