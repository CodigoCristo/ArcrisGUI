# ================================================================================================
# escritorios/pantheon.sh — Entorno de escritorio: Pantheon
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="PANTHEON").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando PANTHEON Desktop...${NC}"
install_pacman_chroot_with_retry "pantheon"
install_pacman_chroot_with_retry "udisks2"               # Montaje automático de discos
install_pacman_chroot_with_retry "loupe"
install_pacman_chroot_with_retry "showtime"
install_pacman_chroot_with_retry "papers"
install_pacman_chroot_with_retry "gnome-console"
install_pacman_chroot_with_retry "gnome-keyring"
install_pacman_chroot_with_retry "lightdm"
install_pacman_chroot_with_retry "lightdm-pantheon-greeter"
chroot /mnt /bin/bash -c "systemctl enable lightdm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
chroot /mnt /bin/bash -c "pacman -Q orca >/dev/null 2>&1 && pacman -Rdd orca --noconfirm; exit 0"
chroot /mnt /bin/bash -c "pacman -Q onboard >/dev/null 2>&1 && pacman -Rdd onboard --noconfirm; exit 0"
sed -i '$d' /mnt/etc/lightdm/Xsession
sed -i '$a io.elementary.wingpanel &\nplank &\nexec gala' /mnt/etc/lightdm/Xsession
