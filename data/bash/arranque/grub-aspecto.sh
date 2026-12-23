# ================================================================================================
# arranque/grub-aspecto.sh — Aspecto del menú de GRUB: tema, entradas e iconos
# ================================================================================================
# Se ejecuta al cargarse. Lo carga arranque/grub.sh justo antes de generar
# grub.cfg, con GRUB ya instalado y GRUB_DEFAULT_FILE (/mnt/etc/default/grub) definido.
#
# Qué hace:
#   1. Copia el tema de Arcris a /boot/grub/themes/arcris y lo activa.
#   2. Quita del menú las entradas «(EFI BootNext)» que GRUB añade por su cuenta.
#   3. Da icono a «Advanced options» y a «UEFI Firmware Settings».
#
# Todo esto es decoración: si algo falla se avisa y GRUB queda con su menú de
# texto de siempre, que arranca igual.

# Pone VARIABLE="valor" en /etc/default/grub, sustituyendo la línea que hubiera
# (también si estaba comentada como ejemplo).
_grub_ajuste() {
    local variable="$1" valor="$2"

    sed -i "/^#\?${variable}=/d" "$GRUB_DEFAULT_FILE"
    echo "${variable}=\"${valor}\"" >> "$GRUB_DEFAULT_FILE"
}

# ── 1. Tema ────────────────────────────────────────────────────────────────────
# El tema viene en dos tamaños (data/bash/config/grub): GRUB no agranda letras
# ni iconos con la resolución, así que para pantallas de 2K hay una carpeta con
# todo más grande. Se elige por la resolución que tiene la pantalla ahora.
GRUB_TEMAS_ORIGEN="$ARCRIS_CONFIG/grub"
GRUB_TEMA_DESTINO="/boot/grub/themes/arcris"

# Imprime "ancho alto" de la pantalla (la mayor, si hay varias). Vacío si no se sabe.
_grub_pantalla() {
    local archivo tam ancho alto mejor_ancho=0 mejor_alto=0

    for archivo in /sys/class/graphics/fb*/virtual_size; do
        [ -r "$archivo" ] || continue
        tam=$(cat "$archivo" 2>/dev/null) || continue
        ancho="${tam%,*}"
        alto="${tam#*,}"
        if [[ "$ancho" =~ ^[0-9]+$ && "$alto" =~ ^[0-9]+$ ]] && [ "$alto" -gt "$mejor_alto" ]; then
            mejor_ancho="$ancho"
            mejor_alto="$alto"
        fi
    done

    [ "$mejor_alto" -gt 0 ] && echo "$mejor_ancho $mejor_alto"
}

GRUB_PANTALLA_ANCHO=0
GRUB_PANTALLA_ALTO=0
if read -r GRUB_PANTALLA_ANCHO GRUB_PANTALLA_ALTO < <(_grub_pantalla); then
    info "Pantalla detectada: ${GRUB_PANTALLA_ANCHO}x${GRUB_PANTALLA_ALTO}"
else
    GRUB_PANTALLA_ANCHO=0
    GRUB_PANTALLA_ALTO=0
    info "No se pudo leer la resolución de la pantalla: se usa el tema de 1080p"
fi

# En BIOS GRUB rara vez pasa de 1080p (depende de la tarjeta), así que el tema
# grande solo se usa en UEFI.
if [ "$FIRMWARE_TYPE" = "UEFI" ] && [ "$GRUB_PANTALLA_ALTO" -ge 1440 ]; then
    GRUB_TEMA_VARIANTE="arcris-2k"
else
    GRUB_TEMA_VARIANTE="arcris-1080p"
fi

if [ -f "$GRUB_TEMAS_ORIGEN/$GRUB_TEMA_VARIANTE/theme.txt" ]; then
    rm -rf "/mnt$GRUB_TEMA_DESTINO"
    mkdir -p "/mnt/boot/grub/themes"
    if cp -r "$GRUB_TEMAS_ORIGEN/$GRUB_TEMA_VARIANTE" "/mnt$GRUB_TEMA_DESTINO"; then
        _grub_ajuste GRUB_THEME "$GRUB_TEMA_DESTINO/theme.txt"

        # El tema necesita la terminal gráfica de GRUB, no la de texto
        sed -i 's/^GRUB_TERMINAL_OUTPUT=console/#&/' "$GRUB_DEFAULT_FILE"

        # Resolución del menú: la de la pantalla y, si GRUB no puede con ella,
        # la que él elija. En BIOS se deja la lista que trae Arch.
        if [ "$FIRMWARE_TYPE" = "UEFI" ] && [ "$GRUB_PANTALLA_ALTO" -gt 0 ]; then
            _grub_ajuste GRUB_GFXMODE "${GRUB_PANTALLA_ANCHO}x${GRUB_PANTALLA_ALTO},auto"
        fi
        ok "Tema de GRUB: $GRUB_TEMA_VARIANTE (en $GRUB_TEMA_DESTINO)"
    else
        rm -rf "/mnt$GRUB_TEMA_DESTINO"
        aviso "No se pudo copiar el tema de GRUB: el menú será el de texto"
    fi
else
    aviso "No se encontró el tema de GRUB en $GRUB_TEMAS_ORIGEN/$GRUB_TEMA_VARIANTE: el menú será el de texto"
fi

# ── 2. Entradas que sobran ─────────────────────────────────────────────────────
# Desde GRUB 2.14, /etc/grub.d/31_efi_bootnext añade una entrada «(EFI BootNext)»
# por cada cosa que conoce el firmware (el CD, el disco, el propio GRUB…).
# «UEFI Firmware Settings» y «Advanced options» no se tocan.
_grub_ajuste GRUB_DISABLE_BOOTNEXT "true"
ok "Entradas «EFI BootNext» desactivadas"

# ── 3. Iconos ──────────────────────────────────────────────────────────────────
# El tema pone icono según la «clase» de cada entrada. GRUB solo se la da a la
# del sistema; a «Advanced options» y a «UEFI Firmware Settings» hay que
# añadírsela en los scripts que generan el menú. Como una actualización del
# paquete grub restaura esos scripts, queda un hook de pacman que la repone.
cat > /mnt/usr/local/bin/arcris-grub-iconos << 'ICONOS'
#!/bin/sh
# Arcris: da a dos entradas del menú de GRUB la clase con la que el tema les
# pone icono. Se puede ejecutar las veces que haga falta: no repite el cambio.
# Lo lanza el hook /etc/pacman.d/hooks/arcris-grub-iconos.hook al actualizar grub.
#
# Después hay que regenerar el menú:  grub-mkconfig -o /boot/grub/grub.cfg

# «Advanced options for …»
if [ -f /etc/grub.d/10_linux ]; then
    sed -i '/submenu .*gnulinux-advanced/ { /--class advanced/! s/ \\\$menuentry_id_option/ --class advanced \\$menuentry_id_option/ }' \
        /etc/grub.d/10_linux
fi

# «UEFI Firmware Settings»
if [ -f /etc/grub.d/30_uefi-firmware ]; then
    sed -i '/menuentry .*uefi-firmware/ { /--class uefi-firmware/! s/ \\\$menuentry_id_option/ --class uefi-firmware \\$menuentry_id_option/ }' \
        /etc/grub.d/30_uefi-firmware
fi
ICONOS
chmod +x /mnt/usr/local/bin/arcris-grub-iconos

mkdir -p /mnt/etc/pacman.d/hooks
cat > /mnt/etc/pacman.d/hooks/arcris-grub-iconos.hook << 'HOOK'
# Arcris: al actualizar grub, sus scripts de /etc/grub.d vuelven a como vienen
# de serie y dos entradas del menú se quedan sin icono. Esto lo repone.
[Trigger]
Operation = Install
Operation = Upgrade
Type = Package
Target = grub

[Action]
Description = Reponiendo los iconos del menú de GRUB (Arcris)...
When = PostTransaction
Exec = /usr/local/bin/arcris-grub-iconos
HOOK

if en_chroot "/usr/local/bin/arcris-grub-iconos"; then
    ok "Iconos de «Advanced options» y «UEFI Firmware Settings» preparados"
else
    aviso "No se pudieron preparar los iconos de dos entradas del menú de GRUB"
fi
