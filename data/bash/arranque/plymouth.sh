# ================================================================================================
# arranque/plymouth.sh — Animación de arranque (Plymouth)
# ================================================================================================
# Se ejecuta al cargarse. Es el paso «Instalando la animación de arranque», que
# solo existe cuando se eligió Plymouth en Extras (ver lib/progreso.sh).
#
# PLYMOUTH (elegido en Extras):
#   none      sin animación (este archivo no se ejecuta)
#   classic   Plymouth con el tema que trae de serie
#   arch      tema arch-boot-orbital-dot   https://github.com/mrtxee/arch-plymouth-themes
#   darwin    tema arch-darwin             https://github.com/armoredvortex/plymouth-theme-arch-darwin
#
# Qué hace:
#   1. Instala el paquete plymouth.
#   2. Descarga el tema elegido (si no es el de serie) y lo deja como tema por defecto.
#   3. Añade el hook «plymouth» a mkinitcpio y regenera el initramfs.
#
# Los parámetros del kernel (quiet splash) no se ponen aquí: los añade el gestor
# de arranque, que los pide a kernel_parametros_plymouth (arranque/comun.sh).
#
# Plymouth es un adorno: si algo falla aquí se avisa y la instalación sigue.
# El sistema arranca igual, con los mensajes de siempre.

PLYMOUTH_TEMAS="/mnt/usr/share/plymouth/themes"
PLYMOUTH_DESCARGA="/tmp/arcris-plymouth"          # dentro del sistema instalado
PLYMOUTH_TEMA=""                                  # vacío = el que trae Plymouth

titulo "Instalando Plymouth ($PLYMOUTH)"

case "$PLYMOUTH" in
    classic|arch|darwin) ;;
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

# Descarga un repositorio de temas dentro del sistema instalado (allí está git,
# que se instaló en el paso 4). Pocos intentos: un tema no merece media hora.
_plymouth_descargar() {
    local url="$1"

    rm -rf "/mnt$PLYMOUTH_DESCARGA"
    ARCRIS_MAX_INTENTOS=3 run_command_with_retry \
        "chroot /mnt git clone --depth 1 '$url' '$PLYMOUTH_DESCARGA'"
}

# Deja los permisos normales de un tema del sistema
_plymouth_permisos() {
    chown -R root:root "$1"
    chmod -R u=rwX,go=rX "$1"
}

case "$PLYMOUTH" in
    arch)
        info "Descargando el tema arch-boot-orbital-dot..."
        if _plymouth_descargar "https://github.com/mrtxee/arch-plymouth-themes.git" \
           && [ -f "/mnt$PLYMOUTH_DESCARGA/arch-boot-orbital-dot/arch-boot-orbital-dot.plymouth" ]; then
            rm -rf "$PLYMOUTH_TEMAS/arch-boot-orbital-dot"
            # El tema busca sus archivos en /usr/share/plymouth/themes/arch-boot-orbital-dot:
            # la carpeta tiene que llamarse exactamente así.
            if cp -r "/mnt$PLYMOUTH_DESCARGA/arch-boot-orbital-dot" "$PLYMOUTH_TEMAS/"; then
                _plymouth_permisos "$PLYMOUTH_TEMAS/arch-boot-orbital-dot"
                PLYMOUTH_TEMA="arch-boot-orbital-dot"
            fi
        fi
        ;;
    darwin)
        info "Descargando el tema arch-darwin..."
        if _plymouth_descargar "https://github.com/armoredvortex/plymouth-theme-arch-darwin.git" \
           && [ -f "/mnt$PLYMOUTH_DESCARGA/arch-darwin.plymouth" ] \
           && [ -f "/mnt$PLYMOUTH_DESCARGA/assets/arch-darwin.script" ]; then
            rm -rf "$PLYMOUTH_TEMAS/arch-darwin"
            # Misma disposición que su PKGBUILD: el descriptor arriba y lo demás en assets/
            if mkdir -p "$PLYMOUTH_TEMAS/arch-darwin/assets" \
               && cp "/mnt$PLYMOUTH_DESCARGA/arch-darwin.plymouth" "$PLYMOUTH_TEMAS/arch-darwin/" \
               && cp "/mnt$PLYMOUTH_DESCARGA/assets/"*.png "/mnt$PLYMOUTH_DESCARGA/assets/arch-darwin.script" \
                     "$PLYMOUTH_TEMAS/arch-darwin/assets/"; then
                _plymouth_permisos "$PLYMOUTH_TEMAS/arch-darwin"
                PLYMOUTH_TEMA="arch-darwin"
            fi
        fi
        ;;
esac
rm -rf "/mnt$PLYMOUTH_DESCARGA"

if [ "$PLYMOUTH" != "classic" ] && [ -z "$PLYMOUTH_TEMA" ]; then
    aviso "No se pudo descargar el tema elegido: se usará el que trae Plymouth"
fi

if [ -n "$PLYMOUTH_TEMA" ]; then
    if en_chroot "plymouth-set-default-theme $PLYMOUTH_TEMA"; then
        ok "Tema de Plymouth: $PLYMOUTH_TEMA"
    else
        aviso "No se pudo activar el tema $PLYMOUTH_TEMA: se usará el que trae Plymouth"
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
