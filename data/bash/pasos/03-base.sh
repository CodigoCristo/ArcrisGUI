# ================================================================================================
# Paso 3 — Sistema base: pacstrap, herramientas de disco, chroot, fstab y kernel
# ================================================================================================
# Se ejecuta al cargarse.

titulo "Instalando paquetes principales de la distribución"

# Sin esto, pacstrap instalaría en la memoria del LiveCD
mountpoint -q /mnt || fatal "No hay ninguna partición montada en /mnt: el particionado no terminó bien"

esencial install_pacstrap_with_retry "base"
esencial install_pacstrap_with_retry "base-devel"
install_pacstrap_with_retry "lsb-release"

# ── Herramientas según lo que se usa en el disco ───────────────────────────────
# (FS_EN_USO, USA_CIFRADO y USA_LVM los dejó el paso 2, sea automático o manual)
info "Instalando herramientas para: $FS_EN_USO"

if fs_en_uso btrfs; then
    if [ "$ROOT_FS" = "btrfs" ]; then
        esencial install_pacstrap_with_retry "btrfs-progs"
    else
        install_pacstrap_with_retry "btrfs-progs"
    fi
    install_pacstrap_with_retry "btrfsmaintenance"
    install_pacstrap_with_retry "snapper"
    if [ "$PARTITION_MODE" = "manual" ]; then
        install_pacstrap_with_retry "timeshift"
    else
        install_pacstrap_with_retry "btrfs-assistant"
    fi
fi

if fs_en_uso xfs; then
    if [ "$ROOT_FS" = "xfs" ]; then
        esencial install_pacstrap_with_retry "xfsprogs"
    else
        install_pacstrap_with_retry "xfsprogs"
    fi
fi

fs_en_uso fat32 && install_pacstrap_with_retry "dosfstools"
fs_en_uso vfat  && install_pacstrap_with_retry "dosfstools"
fs_en_uso ntfs  && install_pacstrap_with_retry "ntfs-3g"
fs_en_uso f2fs  && install_pacstrap_with_retry "f2fs-tools"
fs_en_uso jfs   && install_pacstrap_with_retry "jfsutils"

if [ "$USA_CIFRADO" = true ]; then
    info "Instalando herramientas de cifrado LUKS..."
    esencial install_pacstrap_with_retry "cryptsetup"
fi

if [ "$USA_LVM" = true ]; then
    info "Instalando herramientas LVM..."
    esencial install_pacstrap_with_retry "lvm2"
    install_pacstrap_with_retry "device-mapper"
    install_pacstrap_with_retry "thin-provisioning-tools"
fi

# ── chroot ─────────────────────────────────────────────────────────────────────
setup_chroot_mounts
update_system_chroot

# Mirrors del LiveCD (ya ordenados por velocidad) para el sistema instalado
cp /etc/pacman.d/mirrorlist /mnt/etc/pacman.d/mirrorlist

# ── fstab ──────────────────────────────────────────────────────────────────────
generar_fstab

# ── Kernel ─────────────────────────────────────────────────────────────────────
titulo "Instalando kernel: $SELECTED_KERNEL"

case "$SELECTED_KERNEL" in
    "linux")
        esencial install_pacman_chroot_with_retry "linux linux-firmware linux-headers"
        ;;
    "linux-hardened")
        esencial install_pacman_chroot_with_retry "linux-hardened linux-firmware linux-hardened-headers"
        ;;
    "linux-lts")
        esencial install_pacman_chroot_with_retry "linux-lts linux-firmware linux-lts-headers"
        ;;
    "linux-rt-lts")
        esencial install_pacman_chroot_with_retry "linux-rt-lts linux-firmware linux-rt-lts-headers"
        ;;
    "linux-zen")
        esencial install_pacman_chroot_with_retry "linux-zen linux-firmware linux-zen-headers"
        ;;
    *)
        aviso "Kernel no reconocido '$SELECTED_KERNEL': se instala linux"
        SELECTED_KERNEL="linux"
        esencial install_pacman_chroot_with_retry "linux linux-firmware linux-headers"
        ;;
esac

# pacman.conf del instalador (multilib, colores, descargas en paralelo)
update_system_chroot
cp "$ARCRIS_DATOS/pacman.conf" /mnt/etc/pacman.conf
update_system_chroot
pausa
