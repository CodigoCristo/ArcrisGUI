# ================================================================================================
# arranque/plymouth.sh — Animación de arranque (Plymouth)
# ================================================================================================
# Se ejecuta al cargarse. Es el paso «Instalando la animación de arranque», que
# solo existe cuando se eligió Plymouth en Extras (ver lib/progreso.sh).
#
# PLYMOUTH (elegido en Extras):
#   none      sin animación (este archivo no se ejecuta)
#   classic   Plymouth con el tema que trae de serie
#   arch      tema arcris-puntos:  logo de Arch con su nombre y tres puntos que laten
#   darwin    tema arcris-circulo: logo de Arch en blanco y un círculo de carga
#
# Los dos temas de Arcris vienen con el instalador, en config/plymouth/ (se
# generan con tools/plymouth-temas/generar.py): no se descarga nada.
#
# Qué hace:
#   1. Instala el paquete plymouth.
#   2. Copia el tema elegido (si no es el de serie) y lo deja como tema por defecto.
#   3. Añade el hook «plymouth» a mkinitcpio y regenera el initramfs.
#
# Los parámetros del kernel (quiet splash) no se ponen aquí: los añade el gestor
# de arranque, que los pide a kernel_parametros_plymouth (arranque/comun.sh).
#
# Plymouth es un adorno: si algo falla aquí se avisa y la instalación sigue.
# El sistema arranca igual, con los mensajes de siempre.

PLYMOUTH_ORIGEN="$ARCRIS_CONFIG/plymouth"          # los temas que trae el instalador
PLYMOUTH_TEMAS="/mnt/usr/share/plymouth/themes"
PLYMOUTH_TEMA=""                                  # vacío = el que trae Plymouth

titulo "Instalando Plymouth ($PLYMOUTH)"

case "$PLYMOUTH" in
    classic) ;;
    arch)    PLYMOUTH_TEMA="arcris-puntos" ;;
    darwin)  PLYMOUTH_TEMA="arcris-circulo" ;;
    *)
        aviso "Opción de Plymouth no reconocida '$PLYMOUTH': no se instala la animación"
        return 0
        ;;
esac

# ── 1. Paquete ─────────────────────────────────────────────────────────────────
if ! install_pacman_chroot_with_retry "plymouth"; then
    aviso "No se pudo instalar Plymouth: el sistema arrancará sin animación"
    return 0
fi

# ── 2. Tema ────────────────────────────────────────────────────────────────────
# El tema busca sus imágenes en /usr/share/plymouth/themes/<nombre>: la carpeta
# tiene que llamarse exactamente como él.
if [ -n "$PLYMOUTH_TEMA" ]; then
    if [ -f "$PLYMOUTH_ORIGEN/$PLYMOUTH_TEMA/$PLYMOUTH_TEMA.plymouth" ] \
       && rm -rf "${PLYMOUTH_TEMAS:?}/$PLYMOUTH_TEMA" \
       && mkdir -p "$PLYMOUTH_TEMAS" \
       && cp -r "$PLYMOUTH_ORIGEN/$PLYMOUTH_TEMA" "$PLYMOUTH_TEMAS/"; then
        chown -R root:root "$PLYMOUTH_TEMAS/$PLYMOUTH_TEMA"
        chmod -R u=rwX,go=rX "$PLYMOUTH_TEMAS/$PLYMOUTH_TEMA"

        if en_chroot "plymouth-set-default-theme $PLYMOUTH_TEMA"; then
            ok "Tema de Plymouth: $PLYMOUTH_TEMA"
        else
            aviso "No se pudo activar el tema $PLYMOUTH_TEMA: se usará el que trae Plymouth"
        fi
    else
        aviso "No se pudo copiar el tema $PLYMOUTH_TEMA desde $PLYMOUTH_ORIGEN: se usará el que trae Plymouth"
    fi
else
    ok "Tema de Plymouth: el de serie"
fi

# ── 3. Initramfs ───────────────────────────────────────────────────────────────
# El hook «plymouth» va después de udev y antes de «encrypt», para que la clave
# de cifrado se pida dentro de la animación. «kms» carga pronto el driver de
# video y la animación aparece desde el principio; con el driver propietario de
# NVIDIA no se añade (metería nouveau en el initramfs) y se usa la pantalla
# básica del firmware (plymouth.use-simpledrm, lo añade el gestor de arranque).
PLYMOUTH_HOOKS_ANTES=$(grep '^HOOKS=' /mnt/etc/mkinitcpio.conf)

if ! grep -q '^HOOKS=.*\bplymouth\b' /mnt/etc/mkinitcpio.conf; then
    sed -i '/^HOOKS=/ s/\budev\b/udev plymouth/' /mnt/etc/mkinitcpio.conf
fi
case "$DRIVER_VIDEO" in
    nvidia*) ;;
    *)
        if ! grep -q '^HOOKS=.*\bkms\b' /mnt/etc/mkinitcpio.conf; then
            sed -i '/^HOOKS=/ s/\bmodconf\b/modconf kms/' /mnt/etc/mkinitcpio.conf
        fi
        ;;
esac

if ! grep -q '^HOOKS=.*\bplymouth\b' /mnt/etc/mkinitcpio.conf; then
    aviso "No se pudo añadir el hook plymouth a mkinitcpio.conf: el sistema arrancará sin animación"
    return 0
fi
ok "$(grep '^HOOKS=' /mnt/etc/mkinitcpio.conf)"

info "Generando initramfs con Plymouth (los avisos de firmware son normales)..."
if en_chroot "mkinitcpio -P"; then
    ok "Initramfs generado con Plymouth"
else
    # Mejor sin animación que con un initramfs dudoso: volver a los hooks de antes
    aviso "mkinitcpio falló con Plymouth: se quita la animación y se regenera el initramfs"
    sed -i "s|^HOOKS=.*|$PLYMOUTH_HOOKS_ANTES|" /mnt/etc/mkinitcpio.conf
    en_chroot "mkinitcpio -P" || en_chroot "mkinitcpio -p $SELECTED_KERNEL" || true
fi

if [ ! -f "/mnt/boot/initramfs-$SELECTED_KERNEL.img" ]; then
    fatal "No se generó /boot/initramfs-$SELECTED_KERNEL.img: el sistema no podría arrancar"
fi

ok "Plymouth instalado"
pausa
