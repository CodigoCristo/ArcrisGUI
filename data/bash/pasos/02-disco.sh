# ================================================================================================
# Paso 2 — Preparar el disco: liberar, particionar, formatear y montar en /mnt
# ================================================================================================
# Se ejecuta al cargarse. AQUÍ SE BORRAN DATOS.
#
# Es el único sitio que decide entre los dos modos de particionado:
#     PARTITION_MODE="auto"    → disco/automatico.sh   (usa el disco entero)
#     PARTITION_MODE="manual"  → disco/manual.sh       (lo diseñado en el editor de particiones)
#
# Al terminar, el sistema nuevo está montado en /mnt y las variables de
# "resultado del particionado" (ver disco/comun.sh) están rellenas.

titulo "Firmware detectado: $FIRMWARE_TYPE"

# Soltar lo que quede de un intento anterior y todo lo que use el disco elegido
cleanup_chroot_mounts
liberar_disco

case "$PARTITION_MODE" in
    "auto")
        # shellcheck disable=SC1091
        source "$ARCRIS_DIR/disco/automatico.sh"
        partition_auto
        ;;
    "manual")
        # shellcheck disable=SC1091
        source "$ARCRIS_DIR/disco/manual.sh"
        partition_manual
        ;;
    *)
        fatal "Modo de particionado no válido: $PARTITION_MODE"
        ;;
esac

titulo "Particiones montadas"
lsblk -o NAME,FSTYPE,SIZE,MOUNTPOINT | grep -E "(NAME|/mnt)"

info "Resultado del particionado:"
info "  • Raíz: $ROOT_FS${ROOT_SUBVOLUMEN:+ (subvolumen $ROOT_SUBVOLUMEN)}"
info "  • Sistemas de archivos en uso: $FS_EN_USO"
info "  • Partición EFI montada en: ${ESP_MONTAJE:-(no aplica: BIOS)}"
info "  • LVM: $USA_LVM | Cifrado: $USA_CIFRADO${CRYPT_ROOT_NOMBRE:+ (raíz: $CRYPT_ROOT_NOMBRE)}"
info "  • Swap en disco: ${SWAP_SIZE_MIB}MiB"
pausa
