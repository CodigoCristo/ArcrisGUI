# ================================================================================================
# Paso 4 — Configurar el sistema: idioma, equipo, usuario, sudo, initramfs, zram y crypttab
# ================================================================================================
# Se ejecuta al cargarse.

titulo "Configurando sistema base"

# ── Zona horaria ───────────────────────────────────────────────────────────────
en_chroot "ln -sf /usr/share/zoneinfo/$TIMEZONE /etc/localtime"
en_chroot "hwclock --systohc" || aviso "hwclock --systohc falló"

# ── Idioma (LOCALE ya trae el .UTF-8, por ejemplo es_PE.UTF-8) ─────────────────
if ! grep -qxF "$LOCALE UTF-8" /mnt/etc/locale.gen 2>/dev/null; then
    echo "$LOCALE UTF-8" >> /mnt/etc/locale.gen
fi
en_chroot "locale-gen" || aviso "locale-gen falló"
echo "LANG=$LOCALE" > /mnt/etc/locale.conf

# ── Teclado de la consola (va antes de mkinitcpio: el initramfs lo copia) ──────
echo "KEYMAP=$KEYMAP_TTY" > /mnt/etc/vconsole.conf
echo "FONT=lat9w-16" >> /mnt/etc/vconsole.conf

# ── Nombre del equipo ──────────────────────────────────────────────────────────
echo "$HOSTNAME" > /mnt/etc/hostname
cat > /mnt/etc/hosts << EOF
127.0.0.1	localhost
::1		localhost
127.0.1.1	$HOSTNAME.localdomain	$HOSTNAME
EOF

# ── Usuarios y contraseñas ─────────────────────────────────────────────────────
titulo "Configurando usuarios"

GRUPOS_USUARIO="wheel,audio,video,optical,storage,input"

printf '%s\n' "root:$PASSWORD_ROOT" | chroot /mnt chpasswd || fatal "No se pudo poner la contraseña de root"

if grep -q "^$USER:" /mnt/etc/passwd; then
    info "El usuario $USER ya existe: se actualizan sus grupos"
    en_chroot "usermod -aG $GRUPOS_USUARIO $USER" || aviso "No se pudieron actualizar los grupos de $USER"
else
    en_chroot "useradd -m -G $GRUPOS_USUARIO -s /bin/bash $USER" || fatal "No se pudo crear el usuario $USER"
fi
printf '%s\n' "$USER:$PASSWORD_USER" | chroot /mnt chpasswd || fatal "No se pudo poner la contraseña de $USER"
ok "Usuario $USER creado"

# ── sudo sin contraseña SOLO mientras dura la instalación ──────────────────────
titulo "Configurando permisos sudo temporales"
install_pacstrap_with_retry "sudo"
sudo_temporal_activar

# ── Herramientas básicas (git hace falta antes de compilar nada de AUR) ────────
titulo "Instalando herramientas básicas"
update_system_chroot
esencial install_pacman_chroot_with_retry "git"
install_pacman_chroot_with_retry "curl"
install_pacman_chroot_with_retry "wget"
install_pacman_chroot_with_retry "nano"
install_pacman_chroot_with_retry "fastfetch"
install_pacman_chroot_with_retry "reflector"
install_pacman_chroot_with_retry "python"
install_pacman_chroot_with_retry "rsync"
install_pacman_chroot_with_retry "xdg-user-dirs"

# yay se instala siempre: el instalador lo necesita para los paquetes de AUR.
# Si el usuario no lo eligió en Extras, se quita en el último paso.
# Se usa yay-bin, que es yay ya compilado (mismo autor): evita descargar Go y
# compilarlo durante la instalación. Deja el mismo programa, /usr/bin/yay.
titulo "Instalando yay (AUR)"
install_aur_with_retry "yay-bin"
install_aur_with_retry "alsi"

# ── initramfs ──────────────────────────────────────────────────────────────────
titulo "Configurando mkinitcpio"

# Módulos según los sistemas de archivos en uso y el cifrado
MKINITCPIO_MODULOS=()
if [ -n "$CRYPT_ROOT_UUID" ]; then
    MKINITCPIO_MODULOS+=(dm_mod dm_crypt)
    [ "$ROOT_FS" = "ext4" ] && MKINITCPIO_MODULOS+=(ext4)
fi
fs_en_uso btrfs && MKINITCPIO_MODULOS+=(btrfs crc32c zstd lzo lz4 zlib_deflate)
fs_en_uso xfs   && MKINITCPIO_MODULOS+=(xfs crc32c)
fs_en_uso ntfs  && MKINITCPIO_MODULOS+=(ntfs3)
fs_en_uso f2fs  && MKINITCPIO_MODULOS+=(f2fs crc32)
fs_en_uso jfs   && MKINITCPIO_MODULOS+=(jfs)

# Quitar repetidos conservando el orden
MKINITCPIO_MODULOS_TXT=""
for _modulo in "${MKINITCPIO_MODULOS[@]}"; do
    case " $MKINITCPIO_MODULOS_TXT " in
        *" $_modulo "*) ;;
        *) MKINITCPIO_MODULOS_TXT="${MKINITCPIO_MODULOS_TXT:+$MKINITCPIO_MODULOS_TXT }$_modulo" ;;
    esac
done
unset _modulo

# Hooks de disco: qué hay que abrir antes de montar la raíz
#   raíz cifrada dentro de un volumen lógico → primero LVM, luego descifrar
#   raíz en LVM dentro de una partición cifrada → primero descifrar, luego LVM
MKINITCPIO_HOOKS_DISCO=""
if [ -n "$CRYPT_ROOT_UUID" ]; then
    if [ "$CRYPT_ROOT_SOBRE_LVM" = true ]; then
        MKINITCPIO_HOOKS_DISCO="lvm2 encrypt "
    elif [ "$USA_LVM" = true ]; then
        MKINITCPIO_HOOKS_DISCO="encrypt lvm2 "
    else
        MKINITCPIO_HOOKS_DISCO="encrypt "
    fi
elif [ "$USA_LVM" = true ]; then
    MKINITCPIO_HOOKS_DISCO="lvm2 "
fi

# keyboard, keymap y consolefont van siempre: sin ellos no se puede escribir la
# clave de cifrado (ni usar la consola de emergencia) con un teclado USB o con
# la distribución de teclado elegida.
MKINITCPIO_HOOKS="base udev autodetect modconf keyboard keymap consolefont block ${MKINITCPIO_HOOKS_DISCO}filesystems fsck"

sed -i "s/^MODULES=.*/MODULES=($MKINITCPIO_MODULOS_TXT)/" /mnt/etc/mkinitcpio.conf
sed -i "s/^HOOKS=.*/HOOKS=($MKINITCPIO_HOOKS)/" /mnt/etc/mkinitcpio.conf
ok "MODULES=($MKINITCPIO_MODULOS_TXT)"
ok "HOOKS=($MKINITCPIO_HOOKS)"

# Con LVM: tener los volúmenes activos para que autodetect los vea
if [ "$USA_LVM" = true ]; then
    vgchange -ay 2>/dev/null || true
    udevadm settle --timeout=10
fi

info "Generando initramfs (los avisos de firmware son normales)..."
if en_chroot "mkinitcpio -P"; then
    ok "Initramfs generado correctamente"
else
    aviso "mkinitcpio -P terminó con errores; reintentando solo con el kernel $SELECTED_KERNEL..."
    en_chroot "mkinitcpio -p $SELECTED_KERNEL" || true
fi

if [ ! -f "/mnt/boot/initramfs-$SELECTED_KERNEL.img" ]; then
    fatal "No se generó /boot/initramfs-$SELECTED_KERNEL.img: el sistema no podría arrancar"
fi
if [ ! -f "/mnt/boot/vmlinuz-$SELECTED_KERNEL" ]; then
    fatal "No existe /boot/vmlinuz-$SELECTED_KERNEL: el kernel no se instaló bien"
fi

# ── zram ───────────────────────────────────────────────────────────────────────
# USA_ZRAM lo lee el paso del gestor de arranque para desactivar zswap.
# SWAP_TYPE es una opción de la pantalla del particionado automático: en manual
# solo existe lo que se diseñó en el editor, así que zram no se añade.
USA_ZRAM=false

if [ "$PARTITION_MODE" = "manual" ]; then
    info "  • Particionado manual: sin zram (la swap, si la hay, es la del diseño)"
elif [ "$SWAP_TYPE" = "none" ]; then
    info "  • SWAP_TYPE=none: sin zram ni swap"
else
    titulo "Configurando zram con zram-generator"

    # RAM total del equipo
    TOTAL_RAM_KB=$(grep MemTotal /proc/meminfo | awk '{print $2}')
    TOTAL_RAM_MB=$((TOTAL_RAM_KB / 1024))
    TOTAL_RAM_GB=$((TOTAL_RAM_MB / 1024))

    # Redondear al GB superior si la fracción >= 512MB (≥ 0.5G) y la RAM total >= 3584MB (3.5G)
    RAM_REMAINDER=$((TOTAL_RAM_MB % 1024))
    if [ $TOTAL_RAM_MB -ge 3584 ] && [ $RAM_REMAINDER -ge 512 ]; then
        TOTAL_RAM_MB=$(( (TOTAL_RAM_GB + 1) * 1024 ))
        info "  • RAM redondeada a $((TOTAL_RAM_MB / 1024))G (fracción >= 0.5G)"
    fi

    # Tamaño de zram según SWAP_TYPE (misma regla que la partición en disco)
    case "$SWAP_TYPE" in
        "zram")   ZRAM_SIZE_MB=$((TOTAL_RAM_MB / 2)) ;;              # solo zram → 50% de RAM
        "half")   ZRAM_SIZE_MB=$((TOTAL_RAM_MB / 2)) ;;              # zram + disco de mitad de RAM
        "equal")  ZRAM_SIZE_MB=$TOTAL_RAM_MB ;;                      # zram + disco igual a RAM
        "custom") ZRAM_SIZE_MB=$(( SWAP_CUSTOM_SIZE * 1024 )) ;;     # SWAP_CUSTOM_SIZE llega en GB
        *)        ZRAM_SIZE_MB=$((TOTAL_RAM_MB / 2)) ;;
    esac
    ZRAM_SIZE_GB=$((ZRAM_SIZE_MB / 1024))

    info "  • RAM total: ${TOTAL_RAM_GB}GB (${TOTAL_RAM_MB}MB)"
    info "  • SWAP_TYPE: ${SWAP_TYPE}"
    info "  • zram calculado: ${ZRAM_SIZE_GB}GB (${ZRAM_SIZE_MB}MB)"

    if install_pacman_chroot_with_retry "zram-generator"; then
        cat > /mnt/etc/systemd/zram-generator.conf << EOF
# Configuración oficial zram-generator
# RAM detectada: ${TOTAL_RAM_GB}GB (${TOTAL_RAM_MB}MB)
# zram calculado: ${ZRAM_SIZE_GB}GB (${ZRAM_SIZE_MB}MB exactos)

[zram0]
zram-size = ${ZRAM_SIZE_MB}
compression-algorithm = zstd
swap-priority = 100
EOF

        # vm.swappiness:
        #   zram puro (sin disco)  → 180  (el kernel puede swapear agresivamente, es RAM comprimida)
        #   zram + partición disco → 60   (preferir zram pero no ignorar la partición)
        if [ "$SWAP_TYPE" = "zram" ]; then
            VM_SWAPPINESS=180
        else
            VM_SWAPPINESS=60
        fi

        cat > /mnt/etc/sysctl.d/99-vm-zram-parameters.conf << EOF
# Optimización para zram — SWAP_TYPE=${SWAP_TYPE}
vm.swappiness = ${VM_SWAPPINESS}
vm.watermark_boost_factor = 0
vm.watermark_scale_factor = 125
vm.page-cluster = 0
EOF

        USA_ZRAM=true
        ok "zram configurado: ${ZRAM_SIZE_GB}GB (${ZRAM_SIZE_MB}MB) con zstd, prioridad 100"
        info "  • vm.swappiness: ${VM_SWAPPINESS}"
        info "  • zswap se desactiva en el gestor de arranque (paso 5)"
        if [ "$SWAP_TYPE" != "zram" ]; then
            info "  • Partición swap en disco activa con prioridad 10 (inferior a zram)"
        fi
    else
        aviso "No se pudo instalar zram-generator: el sistema quedará sin zram"
    fi
fi

# ── Cifrado y LVM en el sistema instalado ──────────────────────────────────────
if [ ${#CRYPTTAB_LINEAS[@]} -gt 0 ]; then
    titulo "Configuración adicional para cifrado LUKS"
    for _linea in "${CRYPTTAB_LINEAS[@]}"; do
        echo "$_linea" >> /mnt/etc/crypttab
        ok "crypttab: $_linea"
    done
    unset _linea
fi

if [ "$USA_LVM" = true ]; then
    activar_servicio "lvm2-monitor.service"
fi
pausa
