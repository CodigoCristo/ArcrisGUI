# ================================================================================================
# Paso 10 — Final: teclado, ayudantes, limpieza, sudo definitivo y desmontaje
# ================================================================================================
# Se ejecuta al cargarse.

# ── Teclado del sistema instalado ──────────────────────────────────────────────
configurar_teclado

# ── Ayudantes propios de Arcris en /usr/local/bin ──────────────────────────────
titulo "Instalando ayudantes de Arcris"

cat > /mnt/usr/local/bin/reflector-update << 'UPDATEREFLECTOR'
#!/bin/bash
# Script para actualizar Reflector
echo "Actualizando Reflector..."
sudo reflector --protocol https --latest 6 --sort rate --save /etc/pacman.d/mirrorlist
sudo pacman -Syyy
echo "✓ Reflector actualizado"
UPDATEREFLECTOR
chmod +x /mnt/usr/local/bin/reflector-update
ok "Script helper creado: /usr/local/bin/reflector-update"

# Limpieza del sistema (config/clear-arch)
if cp "$ARCRIS_CONFIG/clear-arch" /mnt/usr/local/bin/clear-arch; then
    chmod +x /mnt/usr/local/bin/clear-arch
    ok "Script helper creado: /usr/local/bin/clear-arch"
else
    aviso "No se pudo copiar clear-arch"
fi

# ── Última actualización y limpieza de cachés ──────────────────────────────────
update_system_chroot
en_chroot "sudo -u $USER yay -Scc --noconfirm" || true
en_chroot "pacman -Syyy --noconfirm" || true

# ── yay: se instaló para poder usar AUR durante la instalación ─────────────────
if [ "$INSTALL_YAY" = "true" ]; then
    ok "yay se queda instalado (elegido en Extras)"
else
    info "yay no se eligió en Extras: se desinstala"
    # Se instaló como yay-bin; por si acaso se quita también la versión compilada
    # (yay) y su paquete de depuración, que pueden venir de una instalación anterior.
    for _paquete_yay in yay-bin-debug yay-debug yay-bin yay; do
        if en_chroot "pacman -Q $_paquete_yay >/dev/null 2>&1"; then
            en_chroot "pacman -Rns --noconfirm $_paquete_yay" || aviso "No se pudo desinstalar $_paquete_yay"
        fi
    done
    unset _paquete_yay
fi

# ── Permisos del home ──────────────────────────────────────────────────────────
en_chroot "chown -R $USER:$USER /home/$USER" || aviso "No se pudieron ajustar los permisos de /home/$USER"
echo ""
ls "/mnt/home/$USER/"

# ── sudo: quitar el permiso temporal y dejar el definitivo ─────────────────────
titulo "Revirtiendo configuración sudo temporal"
sudo_temporal_revertir
sudo_configurar_definitivo

# ── Información para sistemas cifrados ─────────────────────────────────────────
if [ "$USA_CIFRADO" = true ]; then
    echo ""
    echo -e "${CYAN}═══════════════════════════════════════════════════════════════════════${NC}"
    echo -e "${GREEN}           SISTEMA CIFRADO CON LUKS CONFIGURADO EXITOSAMENTE${NC}"
    echo -e "${CYAN}═══════════════════════════════════════════════════════════════════════${NC}"
    echo ""
    echo -e "${YELLOW}🔐 INFORMACIÓN CRÍTICA SOBRE TU SISTEMA CIFRADO:${NC}"
    echo ""
    echo -e "${GREEN}✓ Configuración aplicada:${NC}"
    echo -e "${CYAN}  • Raíz: $ROOT_FS | LVM: $USA_LVM | Swap en disco: ${SWAP_SIZE_MIB}MiB${NC}"
    if [ -n "$CRYPT_ROOT_UUID" ]; then
        echo -e "${CYAN}  • Contenedor LUKS de la raíz: UUID $CRYPT_ROOT_UUID (se abre como $CRYPT_ROOT_NOMBRE)${NC}"
    fi
    echo ""
    echo -e "${RED}⚠️  ADVERTENCIAS IMPORTANTES:${NC}"
    echo -e "${RED}  • SIN LA CONTRASEÑA LUKS PERDERÁS TODOS TUS DATOS${NC}"
    echo -e "${RED}  • Guarda la contraseña en un lugar seguro${NC}"
    if [ -n "$CRYPT_ROOT_UUID" ]; then
        echo -e "${RED}  • Haz backup del header: cryptsetup luksHeaderBackup /dev/disk/by-uuid/$CRYPT_ROOT_UUID --header-backup-file luks-header.bak${NC}"
    fi
    echo ""
    echo -e "${GREEN}🚀 Al reiniciar:${NC}"
    echo -e "${CYAN}  1. El sistema pedirá tu contraseña LUKS para desbloquear el disco${NC}"
    echo -e "${CYAN}  2. Una vez desbloqueado, el sistema arrancará normalmente${NC}"
    echo -e "${CYAN}  3. Si olvidas la contraseña, no podrás acceder a tus datos${NC}"
    echo ""
    echo -e "${CYAN}═══════════════════════════════════════════════════════════════════════${NC}"
fi

# ── Soltar el disco: queda listo para reiniciar ────────────────────────────────
titulo "Desmontando el sistema instalado"
sync
cleanup_chroot_mounts
liberar_disco

# ── Despedida ──────────────────────────────────────────────────────────────────
echo ""
echo -e "${YELLOW}IMPORTANTE:${NC}"
echo -e "${CYAN}• Reinicia el sistema y retira el medio de instalación${NC}"
echo -e "${CYAN}• El sistema iniciará con $BOOTLOADER${NC}"
if [ -n "$CRYPT_ROOT_UUID" ]; then
    echo -e "${CYAN}• Se solicitará la contraseña de cifrado al iniciar${NC}"
fi
echo -e "${CYAN}• Puedes iniciar sesión con:${NC}"
echo -e "  Usuario: ${GREEN}$USER${NC}"
echo ""

AZUL="\e[1;34m"
GRIS_NEGRITA="\e[1;37m"
RESET="\e[0m"

echo -e "${AZUL}
        ,                       _     _ _
       /#\\        __ _ _ __ ___| |__ | (_)_ __  _   ___  __
      /###\\      / _\` | '__/ __| '_ \\| | | '_ \\| | | \\ \\/ /
     /#####\\    | (_| | | | (__| | | | | | | | | |_| |>  <
    /##,-,##\\    \\__,_|_|  \\___|_| |_|_|_|_| |_|\\__,_/_/\\_\\
   /##(   )##\\
  /#.--   --.#\\ ${RESET}  ${GRIS_NEGRITA}A simple, elegant GNU/Linux distribution.${RESET}
${AZUL} /\`           \`\\
${RESET}"
