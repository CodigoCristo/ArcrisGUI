# ================================================================================================
# Paso 9 — Repositorios del sistema instalado: mirrors, Chaotic-AUR, ArchLinuxCN y CachyOS
# ================================================================================================
# Se ejecuta al cargarse.
#
#   REPOS_MIRROR_MODE     auto (los mirrors que eligió reflector) | manual (REPOS_MIRROR_CUSTOM)
#   REPOS_CHAOTIC_AUR, REPOS_ARCHLINUXCN, REPOS_CACHYOS     true | false
#
# Los repositorios extra se configuran al final, cuando todo lo demás ya está
# instalado: quedan listos para el usuario pero no intervienen en la instalación.

titulo "Configurando repositorios de Arch Linux"

# Configurar mirrorlist según modo
if [ "$REPOS_MIRROR_MODE" = "manual" ]; then
    echo -e "${CYAN}Aplicando mirrorlist personalizado...${NC}"
    printf "%b" "$REPOS_MIRROR_CUSTOM" > /mnt/etc/pacman.d/mirrorlist
    echo -e "${GREEN}✓ Mirrorlist personalizado aplicado${NC}"
elif [ "$REPOS_MIRROR_MODE" = "auto" ]; then
    echo -e "${CYAN}✨ Reflector ya hizo su magia — espejos de alta velocidad seleccionados,"
    echo -e "   rutas optimizadas, latencia al mínimo. Tu sistema descarga a toda máquina. ✓${NC}"
fi

# Chaotic-AUR
if [ "$REPOS_CHAOTIC_AUR" = "true" ]; then
    echo -e "${CYAN}Configurando Chaotic-AUR...${NC}"
    _attempt=1
    while true; do
        wait_for_internet || break
        echo -e "${CYAN}🔄 Intento #$_attempt para configurar Chaotic-AUR${NC}"
        if chroot /mnt /bin/bash -c "
            pacman-key --recv-key 3056513887B78AEB --keyserver keyserver.ubuntu.com && \
            pacman-key --lsign-key 3056513887B78AEB && \
            pacman -U --noconfirm \
                'https://cdn-mirror.chaotic.cx/chaotic-aur/chaotic-keyring.pkg.tar.zst' \
                'https://cdn-mirror.chaotic.cx/chaotic-aur/chaotic-mirrorlist.pkg.tar.zst'
        " && [ -f /mnt/etc/pacman.d/chaotic-mirrorlist ]; then
            if ! grep -q '\[chaotic-aur\]' /mnt/etc/pacman.conf; then
                cat >> /mnt/etc/pacman.conf << 'EOF'

[chaotic-aur]
Include = /etc/pacman.d/chaotic-mirrorlist
EOF
            fi
            echo -e "${GREEN}✓ Chaotic-AUR configurado${NC}"
            break
        else
            if [ "$_attempt" -ge "$ARCRIS_MAX_INTENTOS" ]; then
                echo -e "${RED}✗ No se pudo configurar Chaotic-AUR después de $_attempt intentos; se continúa sin él${NC}"
                _apuntar_fallido "repositorio Chaotic-AUR"
                break
            fi
            echo -e "${YELLOW}⚠️  Falló Chaotic-AUR (intento #$_attempt), reintentando en 5 segundos...${NC}"
            ((_attempt++))
        fi
    done
fi

# ArchLinuxCN
if [ "$REPOS_ARCHLINUXCN" = "true" ]; then
    echo -e "${CYAN}Configurando ArchLinuxCN...${NC}"
    if ! grep -q '\[archlinuxcn\]' /mnt/etc/pacman.conf; then
        cat >> /mnt/etc/pacman.conf << 'EOF'

[archlinuxcn]
Server = https://repo.archlinuxcn.org/$arch
EOF
    fi
    _attempt=1
    while true; do
        wait_for_internet || break
        echo -e "${CYAN}🔄 Intento #$_attempt para instalar archlinuxcn-keyring${NC}"
        if chroot /mnt /bin/bash -c "pacman -Sy --noconfirm archlinuxcn-keyring"; then
            echo -e "${GREEN}✓ ArchLinuxCN configurado${NC}"
            break
        else
            if [ "$_attempt" -ge "$ARCRIS_MAX_INTENTOS" ]; then
                echo -e "${RED}✗ No se pudo configurar ArchLinuxCN después de $_attempt intentos; se continúa sin él${NC}"
                # Sin su llavero el repositorio rompería pacman: se quita de pacman.conf
                sed -i '/^\[archlinuxcn\]$/,/^Server = /d' /mnt/etc/pacman.conf
                _apuntar_fallido "repositorio ArchLinuxCN"
                break
            fi
            echo -e "${YELLOW}⚠️  Falló archlinuxcn-keyring (intento #$_attempt), reintentando en 5 segundos...${NC}"
            ((_attempt++))
        fi
    done
fi

# CachyOS
if [ "$REPOS_CACHYOS" = "true" ]; then
    echo -e "${CYAN}Configurando repositorios CachyOS...${NC}"
    CACHYOS_ARCH="x86-64 (genérico)"
    CPU_MARCH=$(gcc -march=native -Q --help=target 2>&1 | grep -Po "^\s+-march=\s+\K(\w+)$" || true)
    if [ "$CPU_MARCH" = "znver4" ] || [ "$CPU_MARCH" = "znver5" ]; then
        CACHYOS_ARCH="znver4 (AMD Zen 4/5)"
    elif /lib/ld-linux-x86-64.so.2 --help 2>/dev/null | grep -q "x86-64-v4 (supported, searched)"; then
        CACHYOS_ARCH="x86-64-v4"
    elif /lib/ld-linux-x86-64.so.2 --help 2>/dev/null | grep -q "x86-64-v3 (supported, searched)"; then
        CACHYOS_ARCH="x86-64-v3"
    fi
    echo -e "${CYAN}  Arquitectura detectada: ${YELLOW}${CACHYOS_ARCH}${NC}"
    _attempt=1
    while true; do
        wait_for_internet || break
        echo -e "${CYAN}🔄 Intento #$_attempt para configurar CachyOS${NC}"
        rm -rf /tmp/cachyos-repo /tmp/cachyos-repo.tar.xz /mnt/tmp/cachyos-repo 2>/dev/null || true
        if curl -fsSL https://mirror.cachyos.org/cachyos-repo.tar.xz -o /tmp/cachyos-repo.tar.xz && \
           tar xf /tmp/cachyos-repo.tar.xz -C /tmp && \
           cp -r /tmp/cachyos-repo /mnt/tmp/cachyos-repo && \
           chroot /mnt /bin/bash -c "cd /tmp/cachyos-repo && yes | bash ./cachyos-repo.sh"; then
            rm -rf /tmp/cachyos-repo /tmp/cachyos-repo.tar.xz /mnt/tmp/cachyos-repo 2>/dev/null || true
            echo -e "${GREEN}✓ CachyOS configurado (arquitectura detectada automáticamente)${NC}"
            break
        else
            rm -rf /tmp/cachyos-repo /tmp/cachyos-repo.tar.xz /mnt/tmp/cachyos-repo 2>/dev/null || true
            if [ "$_attempt" -ge "$ARCRIS_MAX_INTENTOS" ]; then
                echo -e "${RED}✗ No se pudo configurar CachyOS después de $_attempt intentos; se continúa sin él${NC}"
                _apuntar_fallido "repositorios CachyOS"
                break
            fi
            echo -e "${YELLOW}⚠️  Falló CachyOS (intento #$_attempt), reintentando en 5 segundos...${NC}"
            ((_attempt++))
        fi
    done
fi

# Sincronizar base de datos con los nuevos repositorios
if [ "$REPOS_CHAOTIC_AUR" = "true" ] || [ "$REPOS_ARCHLINUXCN" = "true" ] || [ "$REPOS_CACHYOS" = "true" ]; then
    echo -e "${CYAN}Sincronizando base de datos con los nuevos repositorios...${NC}"
    chroot /mnt /bin/bash -c "pacman -Syy --noconfirm"
    echo -e "${GREEN}✓ Repositorios adicionales listos${NC}"
fi
pausa
