# ================================================================================================
# escritorios/mate.sh — Entorno de escritorio: MATE
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="MATE").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando MATE Desktop...${NC}"
# Soporte Xorg
install_pacman_chroot_with_retry "xorg-server"
install_pacman_chroot_with_retry "xorg-xinit"
install_pacman_chroot_with_retry "xorg-xauth"
install_pacman_chroot_with_retry "xf86-input-libinput"
# Grupos MATE oficiales
install_pacman_chroot_with_retry "mate"
install_pacman_chroot_with_retry "mate-extra"
# Aplicaciones esenciales MATE oficiales
install_pacman_chroot_with_retry "pluma"
install_pacman_chroot_with_retry "atril"
install_pacman_chroot_with_retry "engrampa"
install_pacman_chroot_with_retry "eom"
# Componentes del sistema oficiales
install_pacman_chroot_with_retry "network-manager-applet"
install_pacman_chroot_with_retry "lightdm"
install_pacman_chroot_with_retry "lightdm-slick-greeter"
install_pacman_chroot_with_retry "accountsservice"
# Paquetes de AUR (solo los que realmente están en AUR)
install_pacman_chroot_with_retry "mate-applet-dock"
install_yay_chroot_with_retry "mate-tweak"
install_yay_chroot_with_retry "brisk-menu"
install_pacman_chroot_with_retry "mugshot"
# Configuración de LightDM
configurar_lightdm_slick
chroot /mnt /bin/bash -c "systemctl enable lightdm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
