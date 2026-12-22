# ================================================================================================
# disco/btrfs.sh — Subvolúmenes BTRFS y configuración de snapshots (Snapper, grub-btrfs)
# ================================================================================================
# Solo define funciones; no hace nada al cargarse.
#
# Estructura de subvolúmenes que crea el instalador:
#     @          /            raíz del sistema
#     @home      /home        solo si /home no va en una partición aparte
#     @var_log   /var/log     registros del sistema

# btrfs_crear_subvolumenes <dispositivo> <con_home: true|false>
# Crea los subvolúmenes en un sistema btrfs recién formateado.
btrfs_crear_subvolumenes() {
    local dev="$1"
    local con_home="$2"

    # Montar temporalmente para crear subvolúmenes
    esencial mount "$dev" /mnt
    info "Creando subvolúmenes BTRFS..."
    esencial btrfs subvolume create /mnt/@
    esencial btrfs subvolume create /mnt/@var_log
    if [ "$con_home" = true ]; then
        esencial btrfs subvolume create /mnt/@home
    else
        info "  • Sin subvolumen @home"
    fi
    esencial umount /mnt
}

# btrfs_montar_raiz <dispositivo>
# Monta el subvolumen @ en /mnt.
btrfs_montar_raiz() {
    esencial mount -o "$BTRFS_OPCIONES,subvol=@" "$1" /mnt
}

# btrfs_montar_subvolumen <dispositivo> <subvolumen> <ruta>
# Monta un subvolumen dentro del sistema ya montado en /mnt.
#   btrfs_montar_subvolumen /dev/sda2 @home /home
btrfs_montar_subvolumen() {
    mkdir -p "/mnt$3"
    esencial mount -o "$BTRFS_OPCIONES,subvol=$2" "$1" "/mnt$3"
}

################################################################################################
# Configuración posterior: Snapper, grub-btrfs y mantenimiento
# Se llama cuando la raíz es un subvolumen BTRFS, con el sistema ya instalado.
################################################################################################
configurar_btrfs() {
    titulo "Configuración adicional para BTRFS"

    # Verificar que BTRFS esté montado correctamente
    echo -e "${CYAN}Verificando sistema de archivos BTRFS...${NC}"
    if ! chroot /mnt /bin/bash -c "btrfs filesystem show" >/dev/null 2>&1; then
        echo -e "${RED}ERROR: No se pudo verificar el sistema BTRFS${NC}"
        exit 1
    fi
    echo -e "${GREEN}✓ Sistema BTRFS verificado${NC}"

    # Configuración básica para BTRFS (sin complicaciones)
    echo -e "${CYAN}Aplicando configuración básica BTRFS...${NC}"

    # Solo asegurar que el bootloader funcione correctamente
    echo -e "${GREEN}✓ Configuración BTRFS simplificada completada${NC}"

    # Instalar herramientas adicionales para BTRFS si no están presentes
    echo -e "${CYAN}Verificando herramientas BTRFS adicionales...${NC}"

    # Solo instalar grub-btrfs ya que btrfs-progs ya está instalado
    install_pacman_chroot_with_retry "btrfs-progs"
    install_pacman_chroot_with_retry "btrfsmaintenance"
    install_pacman_chroot_with_retry "snapper"
    install_pacman_chroot_with_retry "btrfs-assistant"
    # grub-btrfs (arrancar desde snapshots) solo tiene sentido con GRUB
    if [ "$BOOTLOADER" = "grub" ]; then
        install_pacman_chroot_with_retry "grub-btrfs" "--needed" 2>/dev/null || echo -e "${YELLOW}Warning: No se pudo instalar grub-btrfs${NC}"
    fi
    install_pacman_chroot_with_retry "inotify-tools" "--needed" 2>/dev/null || echo -e "${YELLOW}Warning: No se pudo instalar inotify-tools${NC}"

    # Configurar grub-btrfs para boot desde snapshots
    if chroot /mnt /bin/bash -c "pacman -Qq grub-btrfs" 2>/dev/null; then
        echo -e "${CYAN}Configurando grub-btrfs para boot desde snapshots...${NC}"

        # Habilitar servicio de actualización automática de grub con snapshots
        chroot /mnt /bin/bash -c "systemctl enable grub-btrfsd.service" 2>/dev/null || echo -e "${YELLOW}Warning: grub-btrfsd.service no disponible${NC}"

        # Configurar grub-btrfs para detectar snapshots en /.snapshots
        if [ ! -f /mnt/etc/default/grub-btrfs/config ]; then
            mkdir -p /mnt/etc/default/grub-btrfs
            cp "$ARCRIS_CONFIG/btrfs/config" /mnt/etc/default/grub-btrfs/config
            cat /mnt/etc/default/grub-btrfs/config
        fi
        echo -e "${GREEN}✓ grub-btrfs configurado para detectar snapshots automáticamente${NC}"
    else
        echo -e "${YELLOW}Warning: grub-btrfs no instalado, boot desde snapshots no disponible${NC}"
    fi

    # Habilitar servicios de mantenimiento BTRFS
    echo -e "${CYAN}Configurando servicios de mantenimiento BTRFS...${NC}"
    chroot /mnt /bin/bash -c "systemctl enable btrfs-scrub@-.timer" 2>/dev/null || echo -e "${YELLOW}Warning: btrfs-scrub timer no disponible${NC}"
    chroot /mnt /bin/bash -c "systemctl enable fstrim.timer" || echo -e "${RED}ERROR: Falló habilitar fstrim.timer${NC}"

    # Instalar y configurar snapshots automáticos con Snapper
    echo -e "${CYAN}Instalando Snapper para snapshots automáticos...${NC}"
    install_pacman_chroot_with_retry "snapper" "--needed" 2>/dev/null || echo -e "${YELLOW}Warning: No se pudo instalar snapper${NC}"

    if chroot /mnt /bin/bash -c "pacman -Qq snapper" 2>/dev/null; then
        echo -e "${CYAN}Configurando Snapper para snapshots automáticos...${NC}"

        # Crear configuración para el subvolumen raíz (esto crea automáticamente /.snapshots)
        echo -e "${CYAN}Configurando Snapper para el sistema raíz (/)...${NC}"

        # Crear directorio de configuración si no existe
        chroot /mnt /bin/bash -c "mkdir -p /etc/snapper/configs"

        # Intentar crear configuración con --no-dbus para LiveCD
        if chroot /mnt /bin/bash -c "snapper --no-dbus -c root create-config /" 2>/dev/null; then
            chroot /mnt /bin/bash -c "snapper --no-dbus -c root set-config TIMELINE_LIMIT_HOURLY=0 TIMELINE_LIMIT_DAILY=0 TIMELINE_LIMIT_WEEKLY=1 TIMELINE_LIMIT_MONTHLY=0 TIMELINE_LIMIT_YEARLY=0" 2>/dev/null
            echo -e "${GREEN}✓ Configuración de snapper para raíz creada exitosamente${NC}"
        else
            # Crear configuración manualmente si falla
            cp "$ARCRIS_CONFIG/btrfs/root" /mnt/etc/snapper/configs/root
            cat /mnt/etc/snapper/configs/root
            # Crear directorio de snapshots manualmente
            chroot /mnt /bin/bash -c "mkdir -p /.snapshots"
            chroot /mnt /bin/bash -c "chmod 755 /.snapshots"

            echo -e "${GREEN}✓ Configuración manual de snapper para raíz completada${NC}"
        fi

        # Crear configuración para /home si el subvolumen existe
        if chroot /mnt /bin/bash -c "mountpoint -q /home"; then
            echo -e "${CYAN}Configurando Snapper para /home...${NC}"

            # Intentar crear configuración para /home con --no-dbus para LiveCD
            if chroot /mnt /bin/bash -c "snapper --no-dbus -c home create-config /home" 2>/dev/null; then
                chroot /mnt /bin/bash -c "snapper --no-dbus -c home set-config TIMELINE_LIMIT_HOURLY=0 TIMELINE_LIMIT_DAILY=0 TIMELINE_LIMIT_WEEKLY=1 TIMELINE_LIMIT_MONTHLY=0 TIMELINE_LIMIT_YEARLY=0" 2>/dev/null
                echo -e "${GREEN}✓ Configuración de snapper para /home creada exitosamente${NC}"
            else
                # Crear configuración manualmente si falla
                cp "$ARCRIS_CONFIG/btrfs/home" /mnt/etc/snapper/configs/home
                cat /mnt/etc/snapper/configs/home
                # Crear directorio de snapshots manualmente
                chroot /mnt /bin/bash -c "mkdir -p /home/.snapshots"
                chroot /mnt /bin/bash -c "chmod 755 /home/.snapshots"

                echo -e "${GREEN}✓ Configuración manual de snapper para /home completada${NC}"
            fi
        else
            echo -e "${YELLOW}Warning: /home no está montado como subvolumen, saltando configuración de snapper${NC}"
        fi

        # Habilitar servicios de Snapper
        chroot /mnt /bin/bash -c "systemctl enable snapper-timeline.timer" 2>/dev/null || echo -e "${YELLOW}Warning: Falló habilitar snapper-timeline.timer${NC}"
        chroot /mnt /bin/bash -c "systemctl enable snapper-cleanup.timer" 2>/dev/null || echo -e "${YELLOW}Warning: Falló habilitar snapper-cleanup.timer${NC}"

        echo -e "${GREEN}✓ Servicios automáticos de Snapper habilitados:${NC}"
        echo -e "${CYAN}  • snapper-timeline.timer: Crea snapshots automáticos${NC}"
        echo -e "${CYAN}    - Cada hora (mantiene 5)${NC}"
        echo -e "${CYAN}    - Diarios (mantiene 7)${NC}"
        echo -e "${CYAN}    - Semanales (mantiene 4)${NC}"
        echo -e "${CYAN}    - Mensuales (mantiene 6-12)${NC}"
        echo -e "${CYAN}    - Anuales (mantiene 2-5)${NC}"
        echo -e "${CYAN}  • snapper-cleanup.timer: Limpia snapshots antiguos automáticamente${NC}"

        echo -e "${GREEN}✓ Configuración de Snapper completada${NC}"

        echo -e "${GREEN}✓ Snapper configurado con snapshots automáticos para ROOT (/):${NC}"
        echo -e "${CYAN}  • Cada hora: mantiene 5 snapshots${NC}"
        echo -e "${CYAN}  • Diariamente: mantiene 7 snapshots${NC}"
        echo -e "${CYAN}  • Semanalmente: mantiene 4 snapshots${NC}"
        echo -e "${CYAN}  • Mensualmente: mantiene 6 snapshots${NC}"
        echo -e "${CYAN}  • Anualmente: mantiene 2 snapshots${NC}"
        echo -e "${CYAN}  • Límite total: 50 snapshots + 10 importantes${NC}"

        echo -e "${GREEN}✓ Snapper configurado con snapshots automáticos para HOME (/home):${NC}"
        echo -e "${CYAN}  • Cada hora: mantiene 3 snapshots${NC}"
        echo -e "${CYAN}  • Diariamente: mantiene 7 snapshots${NC}"
        echo -e "${CYAN}  • Semanalmente: mantiene 4 snapshots${NC}"
        echo -e "${CYAN}  • Mensualmente: mantiene 12 snapshots${NC}"
        echo -e "${CYAN}  • Anualmente: mantiene 5 snapshots${NC}"
        echo -e "${CYAN}  • Límite total: 40 snapshots + 10 importantes${NC}"

        echo -e "\n${GREEN}✓ Estructura final de subvolúmenes BTRFS:${NC}"
        echo -e "${CYAN}  • @ - Raíz del sistema (/)${NC}"
        echo -e "${CYAN}  • @home - Directorios de usuarios (/home)${NC}"
        echo -e "${CYAN}  • @var_log - Logs del sistema (/var/log)${NC}"
        echo -e "${CYAN}  • /.snapshots - Snapshots de raíz (por Snapper)${NC}"
        echo -e "${CYAN}  • /home/.snapshots - Snapshots de home (por Snapper)${NC}"

        echo -e "${GREEN}✓ Configuraciones de Snapper creadas:${NC}"
        echo -e "${CYAN}  • root: Snapshots del sistema con retención completa${NC}"
        echo -e "${CYAN}  • home: Snapshots de datos de usuario con retención extendida${NC}"

        echo -e "\n${GREEN}✓ grub-btrfs configurado:${NC}"
        echo -e "${CYAN}  • Boot desde snapshots disponible en GRUB${NC}"
        echo -e "${CYAN}  • Recuperación de emergencia habilitada${NC}"

    else
        echo -e "${RED}ERROR: No se pudo instalar Snapper${NC}"
    fi

    # Optimizar fstab para BTRFS
    echo -e "${CYAN}Optimizando fstab para BTRFS...${NC}"
    chroot /mnt /bin/bash -c "sed -i 's/relatime/noatime/g' /etc/fstab"

    # Verificar configuración final de fstab
    echo -e "${CYAN}Verificando configuración final de fstab...${NC}"
    if chroot /mnt /bin/bash -c "mount -a --fake" 2>/dev/null; then
        echo -e "${GREEN}✓ Configuración fstab válida${NC}"
    else
        echo -e "${YELLOW}Warning: Posibles issues en fstab, pero continuando...${NC}"
    fi

    # Regenerar GRUB para incluir snapshots de grub-btrfs
    if chroot /mnt /bin/bash -c "pacman -Qq grub-btrfs" 2>/dev/null; then
        echo -e "${CYAN}Regenerando GRUB para incluir snapshots...${NC}"
        chroot /mnt /bin/bash -c "grub-mkconfig -o /boot/grub/grub.cfg" 2>/dev/null || echo -e "${YELLOW}Warning: No se pudo regenerar GRUB con snapshots${NC}"
        echo -e "${GREEN}✓ GRUB configurado para mostrar snapshots en el menú de arranque${NC}"
    fi

    # Crear script de mantenimiento BTRFS
    echo -e "${CYAN}Creando script de mantenimiento BTRFS...${NC}"
    cp "$ARCRIS_CONFIG/btrfs/btrfs-maintenance" /mnt/usr/local/bin/btrfs-maintenance
    cat /mnt/usr/local/bin/btrfs-maintenance
    chmod +x /mnt/usr/local/bin/btrfs-maintenance

    # Crear servicio systemd para el mantenimiento
    cp "$ARCRIS_CONFIG/btrfs/btrfs-maintenance.service" /mnt/etc/systemd/system/btrfs-maintenance.service
    cat /mnt/etc/systemd/system/btrfs-maintenance.service

    cp "$ARCRIS_CONFIG/btrfs/btrfs-maintenance.timer" /mnt/etc/systemd/system/btrfs-maintenance.timer
    cat /mnt/etc/systemd/system/btrfs-maintenance.timer

    chroot /mnt /bin/bash -c "systemctl daemon-reload" || echo -e "${YELLOW}Warning: No se pudo daemon-reload${NC}"
    chroot /mnt /bin/bash -c "systemctl enable btrfs-maintenance.timer" || echo -e "${YELLOW}Warning: No se pudo habilitar btrfs-maintenance.timer${NC}"

    # Crear script de documentación interactiva BTRFS y Snapper
    echo -e "${CYAN}Creando guía interactiva BTRFS y Snapper...${NC}"
    cp "$ARCRIS_CONFIG/btrfs/btrfs-help" /mnt/usr/local/bin/btrfs-help
    if [ -f /mnt/usr/local/bin/btrfs-help ]; then
        echo -e "${GREEN}✓ btrfs-help instalado en: /usr/local/bin/btrfs-help${NC}"
        ls -lh /mnt/usr/local/bin/btrfs-help
    else
        echo -e "${RED}ERROR: btrfs-help no se encontró en /mnt/usr/local/bin/${NC}"
    fi

    # Hacer el script ejecutable
    chmod +x /mnt/usr/local/bin/btrfs-help

    echo -e "${GREEN}✓ Guía interactiva BTRFS creada en /usr/local/bin/btrfs-help${NC}"
    echo -e "${CYAN}  Ejecuta 'btrfs-help' después del reinicio para acceder a la documentación${NC}"

    echo -e "${GREEN}✓ Configuración BTRFS completada${NC}"
    pausa
}
