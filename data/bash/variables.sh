KEYBOARD_LAYOUT="latam"
KEYMAP_TTY="la-latin1"
TIMEZONE="America/Lima"
LOCALE="es_PE.UTF-8"
SELECTED_DISK="/dev/sda"
FILESYSTEM_TYPE="ext4"
HOME_PARTITION="no"
ROOT_SIZE="15"
SWAP_TYPE="zram"
SWAP_CUSTOM_SIZE="1"
ENCRYPTION="false"
ENCRYPTION_KEY=""
PARTITION_MODE="auto"
# >>> PARTICIONADO MANUAL (generado por el editor; no editar) >>>
MANUAL_TABLE_TYPE="gpt"
MANUAL_DISK_SIZE_MIB="228936"
MANUAL_REPARTITION="full"
MANUAL_DELETE_PARTITIONS=(1 2 3)
# numero|tipo|tamano_MiB|sistema|montaje|etiqueta|cifrado|grupo_LVM|formatear|inicio_MiB|origen
MANUAL_PARTITIONS=(
    "1|primary|1024|fat32|/boot/efi|efi|no||yes|0|new"
    "2|primary|120640|ext4|/|root|no||yes|1024|new"
    "3|primary|107272|lvm|none||no|vg0|yes|121664|new"
)
# Clave de cifrado de cada particion (mismo orden; vacia si no se cifra)
MANUAL_PARTITION_KEYS=(
    ""
    ""
    ""
)
MANUAL_VG_NAME="vg0"
# nombre|tamano_MiB|sistema|montaje|etiqueta|cifrado
MANUAL_LVS=(
    "home|107272|ext4|/home|home|yes"
)
# Clave de cifrado de cada volumen logico (mismo orden)
MANUAL_LV_KEYS=(
    "123"
)
# <<< PARTICIONADO MANUAL <<<

# Variables de configuración del usuario
export USER="qwe"
export PASSWORD_USER="123"
export HOSTNAME="arcris"
# La contraseña del usuario también será la contraseña de root
export PASSWORD_ROOT="123"

INSTALLATION_TYPE="WINDOW_MANAGER"
WINDOW_MANAGER="MIST"

# Kernel seleccionado
SELECTED_KERNEL="linux"

# Driver de Video
DRIVER_VIDEO="nvidia-open"

# Driver de Audio
DRIVER_AUDIO="Alsa Audio"

# Driver de WiFi
DRIVER_WIFI="Open Source"

# Driver de Bluetooth
DRIVER_BLUETOOTH="bluetoothctl (terminal)"

# Gestor de arranque (grub, refind, systemd-boot, limine)
BOOTLOADER="grub"

# Shell del sistema (bash, dash, ksh, fish, zsh)
SYSTEM_SHELL="zsh"

# Gestor de inicio (auto = el propio de cada escritorio, sddm, ly)
DISPLAY_MANAGER="auto"

# Animación de arranque Plymouth (none, classic, arch, darwin)
PLYMOUTH="none"

# Herramientas extras
INSTALL_YAY="false"
INSTALL_PARU="false"
INSTALL_FLATPAK="false"

# Configuración de repositorios
REPOS_CHAOTIC_AUR="false"
REPOS_ARCHLINUXCN="false"
REPOS_CACHYOS="false"
REPOS_MIRROR_MODE="auto"

ESSENTIAL_APPS_ENABLED="true"
FILESYSTEMS_ENABLED="false"
COMPRESSION_ENABLED="false"
VIDEO_CODECS_ENABLED="false"
UTILITIES_ENABLED="false"

# Utilities apps seleccionadas por el usuario
UTILITIES_APPS=()

# Configuración de repositorios

REPOS_MIRROR_CUSTOM=""
