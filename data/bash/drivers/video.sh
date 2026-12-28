# ================================================================================================
# drivers/video.sh — Drivers de video según DRIVER_VIDEO
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/06-drivers.sh).
#
# DRIVER_VIDEO (lo elige el programa según la tarjeta y el kernel):
#   Open Source | nvidia-open | nvidia-open-lts | nvidia-open-dkms | nvidia-580xx-dkms |
#   nvidia-470xx-dkms | nvidia-390xx-dkms | mesa-amber | Máquina Virtual
#
# Cómo leer este archivo:
#   1. Qué equipo es            máquina virtual o real, y qué gráficas tiene
#   2. Listas de paquetes       una función por bloque (base, Intel, AMD, NVIDIA...)
#   3. Máquinas virtuales       gráficos y herramientas de invitado
#   4. Elección                 el «case» del final: qué bloques lleva cada driver
#
# Cada paquete se instala por separado: si uno falla, se apunta y se sigue con
# los demás (ver lib/paquetes.sh).
titulo "Instalando drivers de video: $DRIVER_VIDEO"

# Instala uno por uno los paquetes que se le pasan, desde los repositorios.
instalar() {
    local paquete
    for paquete in "$@"; do
        install_pacman_chroot_with_retry "$paquete"
    done
}

# Lo mismo, desde AUR.
instalar_de_aur() {
    local paquete
    for paquete in "$@"; do
        install_yay_chroot_with_retry "$paquete"
    done
}

# ================================================================================================
# 1. Qué equipo es
# ================================================================================================

# ── ¿Es una máquina virtual, y de cuál? ─────────────────────────────────────
# Se pregunta a systemd y no al nombre de la tarjeta gráfica, porque la tarjeta
# no dice quién es el anfitrión: la «VMware SVGA II» la usan VMware y también
# VirtualBox (su tarjeta por defecto, VMSVGA), y la tarjeta por defecto de QEMU
# y Proxmox ni siquiera tiene nombre en lspci.
#
#   oracle     VirtualBox
#   kvm        QEMU con KVM: Proxmox, virt-manager, GNOME Boxes
#   qemu       QEMU sin KVM (emulación pura)
#   vmware     VMware Workstation, Player, ESXi
#   microsoft  Hyper-V
#   none       equipo real
VIRTUALIZACION="$(systemd-detect-virt --vm 2>/dev/null)" || VIRTUALIZACION="none"
[[ -n "$VIRTUALIZACION" ]] || VIRTUALIZACION="none"

# ── ¿Qué gráficas tiene? ────────────────────────────────────────────────────
# Se miran las tres clases de tarjeta: en los portátiles con dos gráficas la
# NVIDIA suele aparecer como «3D controller», no como «VGA».
GRAFICAS="$(lspci | grep -i -E 'vga compatible controller|3d controller|display controller')"
HAY_INTEL=no; HAY_AMD=no; HAY_NVIDIA=no
grep -qi 'intel' <<< "$GRAFICAS" && HAY_INTEL=yes
grep -qi -E 'advanced micro devices|amd|radeon' <<< "$GRAFICAS" && HAY_AMD=yes
grep -qi 'nvidia' <<< "$GRAFICAS" && HAY_NVIDIA=yes

# ================================================================================================
# 2. Listas de paquetes
# ================================================================================================

# Mesa (OpenGL y Vulkan libres, en 64 y 32 bits) y las herramientas para
# comprobar que todo funciona: glxinfo, vdpauinfo, vainfo, vulkaninfo.
# Lo llevan todos los drivers menos mesa-amber.
instalar_base() {
    instalar mesa lib32-mesa mesa-utils lib32-mesa-utils
    instalar vdpauinfo libva-utils vulkan-tools
}

# ── Intel (driver libre) ────────────────────────────────────────────────────
instalar_intel() {
    instalar vulkan-intel lib32-vulkan-intel
    instalar vulkan-icd-loader lib32-vulkan-icd-loader
    instalar linux-firmware-intel
    instalar intel-media-driver      # video por hardware: 5.ª generación en adelante
    instalar libva-intel-driver      # video por hardware: Intel anteriores
    instalar intel-compute-runtime   # OpenCL
    instalar intel-gpu-tools         # monitor de la gráfica (intel_gpu_top)
    instalar vpl-gpu-rt              # codificación de video (Quick Sync)
    instalar libva lib32-libva libvdpau-va-gl
}

# ── AMD / Radeon (driver libre) ─────────────────────────────────────────────
instalar_amd() {
    instalar linux-firmware-radeon linux-firmware-amdgpu
    instalar xf86-video-amdgpu xf86-video-ati
    instalar vulkan-radeon lib32-vulkan-radeon
    instalar vulkan-icd-loader lib32-vulkan-icd-loader
    instalar opencl-mesa             # OpenCL (se puede cambiar por opencl-amd, de AUR)
    instalar libva lib32-libva libvdpau-va-gl
    instalar radeontop               # monitor de la gráfica
}

# ── NVIDIA con el driver libre (nouveau) ────────────────────────────────────
instalar_nouveau() {
    instalar xf86-video-nouveau vulkan-nouveau lib32-vulkan-nouveau
}

# ── NVIDIA con el driver propietario ────────────────────────────────────────
# Lo que llevan todas las series, además del driver.
instalar_nvidia_comun() {
    instalar_base
    instalar vulkan-icd-loader lib32-vulkan-icd-loader
    instalar clinfo ocl-icd          # OpenCL: cargador y herramienta de comprobación
}

# Driver actual, de los repositorios (tarjetas GTX 1600, RTX y posteriores).
#   $1 = módulo del kernel: nvidia-open (kernel linux), nvidia-open-lts
#        (kernel linux-lts) o nvidia-open-dkms (cualquier otro kernel)
instalar_nvidia_actual() {
    local modulo="$1"
    echo "Instalando driver NVIDIA actual: $modulo"
    instalar_nvidia_comun
    instalar "$modulo" nvidia-utils lib32-nvidia-utils
    instalar opencl-nvidia lib32-opencl-nvidia
    instalar nvidia-settings
    instalar libva-nvidia-driver     # video por hardware (VA-API)
    instalar_grafica_integrada si
}

# Driver de una serie antigua, de AUR (se compila con DKMS para cada kernel).
#   $1 = serie: 580xx (GTX 750, 900 y 1000), 470xx (GeForce 600 y 700)
#        o 390xx (GeForce 400 y 500)
#   $2 = "si" si la serie es la 470 o posterior. Solo esas admiten:
#          libva-nvidia-driver   video por hardware con VA-API (pide la 470 o más;
#                                en la 390 va por VDPAU, que ya trae el driver)
#          prime-run             usar la NVIDIA bajo demanda (pide la 435 o más)
instalar_nvidia_antigua() {
    local serie="$1" moderna="$2"
    echo "Instalando driver NVIDIA serie $serie con DKMS (AUR)"
    instalar_nvidia_comun
    if [[ "$moderna" == "si" ]]; then
        instalar libva-nvidia-driver
    fi
    instalar_de_aur "nvidia-$serie-dkms" "nvidia-$serie-utils" "lib32-nvidia-$serie-utils"
    instalar_de_aur "opencl-nvidia-$serie" "lib32-opencl-nvidia-$serie"
    instalar_de_aur "nvidia-$serie-settings"
    instalar_grafica_integrada "$moderna"
}

# Portátiles con dos gráficas: una integrada (Intel o AMD), que es la que mueve
# la pantalla, y la NVIDIA, que se usa cuando un programa la pide. Las funciones
# de NVIDIA de arriba solo instalan lo de NVIDIA; esta añade lo que le falta a
# la integrada (Vulkan y decodificación de video) y, si el driver lo admite,
# «prime-run», la orden para lanzar un programa en la NVIDIA:
#     prime-run steam
#
#   $1 = "si" si este driver de NVIDIA sabe trabajar bajo demanda
#
# En un equipo con una sola gráfica no hace nada.
instalar_grafica_integrada() {
    local con_prime="$1"
    [[ "$HAY_INTEL" == "yes" || "$HAY_AMD" == "yes" ]] || return 0

    echo -e "${YELLOW}Equipo con gráfica integrada además de la NVIDIA - Instalando también sus drivers${NC}"
    if [[ "$HAY_INTEL" == "yes" ]]; then
        instalar vulkan-intel lib32-vulkan-intel
        instalar intel-media-driver   # video por hardware: 5.ª generación en adelante
        instalar libva-intel-driver   # video por hardware: Intel anteriores
        instalar linux-firmware-intel
    fi
    if [[ "$HAY_AMD" == "yes" ]]; then
        instalar vulkan-radeon lib32-vulkan-radeon
    fi

    [[ "$con_prime" == "si" ]] || return 0
    # nvidia-prime depende de «nvidia-utils». Los drivers antiguos de AUR
    # (580xx, 470xx) lo traen con otro nombre y declaran que lo sustituyen;
    # si por lo que sea no quedaron instalados, pacman bajaría el nvidia-utils
    # actual, que no sirve para esa tarjeta. «pacman -T» comprueba que la
    # dependencia ya está cubierta antes de instalar nada.
    if chroot /mnt pacman -T nvidia-utils >/dev/null 2>&1; then
        instalar nvidia-prime         # prime-run
    else
        echo -e "${YELLOW}No se instala nvidia-prime: el driver de NVIDIA no quedó instalado${NC}"
    fi
}

# ── Driver libre: lo que corresponda a cada gráfica del equipo ──────────────
instalar_driver_libre() {
    echo -e "${CYAN}Tarjetas de video detectadas:${NC}"
    echo -e "${CYAN}${GRAFICAS:-(ninguna reconocida)}${NC}"
    instalar_base
    instalar clinfo ocl-icd          # OpenCL: cargador y herramienta de comprobación

    # Con dos gráficas (Intel + NVIDIA, Intel + AMD, AMD + NVIDIA) se instala
    # lo de cada una.
    if [[ "$HAY_INTEL" == "yes" ]]; then
        echo "Detectado hardware Intel - Instalando driver open source intel"
        instalar_intel
    fi
    if [[ "$HAY_AMD" == "yes" ]]; then
        echo "Detectado hardware AMD/Radeon - Instalando driver open source amdgpu"
        instalar_amd
    fi
    if [[ "$HAY_NVIDIA" == "yes" ]]; then
        echo "Detectado hardware NVIDIA - Instalando driver open source nouveau"
        instalar_nouveau
    fi
    if [[ "$HAY_INTEL" == "yes" || "$HAY_AMD" == "yes" ]]; then
        # Acceso directo a la gráfica (codificación de video, OpenCL)
        en_chroot "usermod -aG render,video $USER"
    fi
    [[ "$HAY_INTEL" == "no" && "$HAY_AMD" == "no" && "$HAY_NVIDIA" == "no" ]] || return 0

    # Ninguna gráfica conocida
    if [[ "$VIRTUALIZACION" != "none" ]]; then
        # Máquina virtual sin tarjeta real. Las herramientas de invitado se
        # instalan al final del archivo.
        echo "Detectada máquina virtual ($VIRTUALIZACION) - Instalando sus gráficos"
        case "$VIRTUALIZACION" in
            oracle|vmware) instalar xf86-video-fbdev ;;
        esac
        instalar_graficos_virtuales
    else
        echo "Hardware no detectado - Instalando driver genérico vesa"
        instalar xorg-server xorg-xinit xf86-video-vesa
    fi
}

# ── Intel muy antiguas (i8xx, i915, i945, G33, Atom Pineview) ───────────────
# El Mesa actual ya no las cubre; mesa-amber es la rama que conserva su driver.
instalar_mesa_amber() {
    echo "Instalando drivers de Intel antiguas (mesa-amber)"
    instalar mesa-amber lib32-mesa-amber
    instalar libva-intel-driver      # video por hardware
    instalar vdpauinfo
    instalar xf86-video-intel xf86-video-nouveau xf86-video-ati
}

# ================================================================================================
# 3. Máquinas virtuales
# ================================================================================================

# Gráficos de una máquina virtual sin tarjeta real. Mesa ya trae los drivers de
# todas las tarjetas virtuales (virtio, VMware/VMSVGA, QXL); aquí solo va lo
# que es propio de cada anfitrión.
instalar_graficos_virtuales() {
    case "$VIRTUALIZACION" in
        kvm|qemu|bochs)
            instalar vulkan-virtio   # Vulkan con la tarjeta VirtIO-GPU
            instalar xf86-video-qxl  # tarjeta QXL (SPICE) en Xorg
            instalar libglvnd
            ;;
    esac
}

# Driver «Máquina Virtual»: Mesa y los gráficos del anfitrión.
instalar_maquina_virtual() {
    echo -e "${CYAN}Máquina virtual detectada: $VIRTUALIZACION${NC}"
    echo -e "${CYAN}Tarjeta de video: ${GRAFICAS:-(ninguna reconocida)}${NC}"
    instalar_base
    instalar opencl-mesa vulkan-mesa-layers
    instalar_graficos_virtuales
}

# Herramientas de invitado: lo que hace que la máquina virtual se entienda con
# su anfitrión (pantalla que se ajusta a la ventana, portapapeles compartido,
# apagado limpio desde el panel, hora sincronizada).
#
# No dependen del driver de video: una máquina virtual a la que se le ha pasado
# una tarjeta real (por ejemplo Proxmox con una NVIDIA) usa el driver de esa
# tarjeta y aun así necesita estas herramientas. Por eso se llama al final,
# fuera del «case».
instalar_herramientas_de_invitado() {
    case "$VIRTUALIZACION" in
        none)
            return 0
            ;;
        oracle)
            info "Máquina virtual de VirtualBox - Instalando sus herramientas de invitado"
            instalar virtualbox-guest-utils
            # vboxservice: ajusta la pantalla, sincroniza la hora y monta las
            # carpetas compartidas. El portapapeles lo lleva VBoxClient, que el
            # paquete arranca solo al entrar al escritorio.
            activar_servicio "vboxservice.service"
            # Las carpetas compartidas solo las puede abrir el grupo vboxsf
            if en_chroot "getent group vboxsf >/dev/null"; then
                en_chroot "usermod -aG vboxsf $USER" || aviso "No se pudo añadir $USER al grupo vboxsf"
            fi
            ;;
        kvm|qemu|bochs)
            info "Máquina virtual de QEMU/KVM (Proxmox, virt-manager...) - Instalando sus herramientas de invitado"
            # qemu-guest-agent: apagado limpio y dirección IP visibles desde el
            # anfitrión (el panel de Proxmox lo necesita).
            # spice-vdagent: portapapeles y pantalla ajustable con SPICE.
            # Ninguno de los dos se activa con «systemctl enable»: los arranca
            # el sistema solo cuando la máquina virtual ofrece el canal.
            instalar qemu-guest-agent spice-vdagent
            ;;
        vmware)
            info "Máquina virtual de VMware - Instalando sus herramientas de invitado"
            instalar open-vm-tools
            instalar gtkmm3 libxtst  # sin estos dos no copia/pega ni ajusta la pantalla
            activar_servicio "vmtoolsd.service"
            activar_servicio "vmware-vmblock-fuse.service"
            ;;
        microsoft)
            info "Máquina virtual de Hyper-V - Instalando sus herramientas de invitado"
            instalar hyperv
            activar_servicio "hv_kvp_daemon.service"   # datos del invitado (IP, nombre)
            activar_servicio "hv_vss_daemon.service"   # copias de seguridad en caliente
            ;;
        *)
            info "Máquina virtual ($VIRTUALIZACION): no tiene herramientas de invitado en los repositorios"
            ;;
    esac
}

# ================================================================================================
# 4. Elección: qué lleva cada driver
# ================================================================================================
case "$DRIVER_VIDEO" in
    "Open Source")        instalar_driver_libre ;;

    # NVIDIA actual: el módulo se llama igual que la opción elegida
    "nvidia-open" | "nvidia-open-lts" | "nvidia-open-dkms")
                          instalar_nvidia_actual "$DRIVER_VIDEO" ;;

    # NVIDIA antigua:                    serie  ¿470 o posterior?
    "nvidia-580xx-dkms")  instalar_nvidia_antigua 580xx si ;;
    "nvidia-470xx-dkms")  instalar_nvidia_antigua 470xx si ;;
    "nvidia-390xx-dkms")  instalar_nvidia_antigua 390xx no ;;

    "mesa-amber")         instalar_mesa_amber ;;
    "Máquina Virtual")    instalar_maquina_virtual ;;
    *)
        aviso "Driver de video desconocido: «$DRIVER_VIDEO». No se instala ningún driver de video."
        ;;
esac

instalar_herramientas_de_invitado
