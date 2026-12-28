# Instalador de Arcris: estructura, estado y pruebas pendientes

Estado (22 de diciembre de 2026): **todo el instalador está reescrito con la
estructura nueva y pendiente de probar en máquina virtual.**

- Ninguna instalación real se ha ejecutado. Lo comprobado es: sintaxis de los
  58 archivos (`bash -n`), que no se perdió ningún paquete al repartir los
  archivos, y la lógica de particionado con órdenes simuladas (apartado 6).
- El instalador anterior está intacto en `obsoleto/` y en git
  (`git show HEAD:data/bash/install.sh`).
- `install.sh` vuelve a ser el instalador real. La simulación que solo mostraba
  variables está en `obsoleto/install-simulacion.sh`.
- Hay que volver a compilar el programa (`ninja -C build`) para que los títulos
  nuevos de los pasos salgan traducidos.

## Reglas

1. No se quita ningún paquete ni función en uso sin aprobación. Lo que deja de
   usarse va a `obsoleto/`, no se borra.
2. Los scripts de disco trabajan **siempre en MiB**. `ROOT_SIZE` y
   `SWAP_CUSTOM_SIZE` llegan en GB desde el programa y se convierten al leerlos.
3. `variables.sh` lo escribe el programa; su formato no cambia.
4. Se ejecuta en un LiveCD como root: nada de rutas del equipo de desarrollo.

---

## 1. Estructura

```
data/bash/
├── install.sh                 Solo el orden de las fases
├── variables.sh               Lo escribe el programa
│
├── lib/                       Funciones generales (no hacen nada al cargarse)
│   ├── comun.sh               Colores, titulo/info/ok/aviso, fatal, esencial, rutas
│   ├── progreso.sh            STEPS / STEP / DONE para la pantalla de instalación
│   ├── paquetes.sh            Internet y reintentos (pacman, pacstrap, yay, AUR)
│   ├── chroot.sh              Montajes de chroot, sudo temporal, limpieza al salir
│   └── teclado.sh             configurar_teclado
│
├── disco/                     TODO lo de particionar y formatear
│   ├── comun.sh               Liberar disco, formatear, LUKS, swap, "resultado del particionado"
│   ├── automatico.sh          Particionado y formateado AUTOMÁTICO
│   ├── manual.sh              Particionado y formateado MANUAL (lee MANUAL_*)
│   ├── btrfs.sh               Subvolúmenes, Snapper y grub-btrfs
│   └── fstab.sh               genfstab y comprobaciones
│
├── pasos/                     Las diez fases, en orden
│   ├── 01-livecd.sh           Hora, teclado, llaves, mirrors
│   ├── 02-disco.sh            Libera el disco y llama a automatico.sh o manual.sh
│   ├── 03-base.sh             pacstrap, herramientas de disco, chroot, fstab, kernel
│   ├── 04-sistema.sh          Idioma, equipo, usuario, sudo temporal, yay, initramfs, zram, crypttab
│   ├── 05-arranque.sh         Elige el gestor de arranque; snapshots btrfs
│   ├── 06-drivers.sh          Video, audio, WiFi, Bluetooth, red
│   ├── 07-escritorio.sh       Home del usuario, escritorio o gestor de ventanas, gestor de inicio
│   ├── 08-apps.sh             Shell, herramientas, tipografías, utilidades, extras, paru, Flatpak
│   ├── 09-repos.sh            Mirrors, Chaotic-AUR, ArchLinuxCN, CachyOS
│   └── 10-final.sh            Teclado, ayudantes, quitar yay, sudo definitivo, desmontar
│
├── arranque/                  comun.sh, grub.sh, systemd-boot.sh, refind.sh, limine.sh,
│                              otros-sistemas.sh (os-prober), plymouth.sh (animación de arranque),
│                              grub-aspecto.sh (tema, entradas e iconos del menú de GRUB)
│                              (el aspecto de Limine y de rEFInd lo pone cada uno en su script)
├── drivers/                   video.sh, audio.sh, wifi.sh, bluetooth.sh
├── escritorios/               comun.sh + un archivo por escritorio (13) + kde-tokamak.sh
│   └── wm/                    comun.sh + un archivo por gestor de ventanas (13)
├── config/                    Lo que se copia al sistema instalado:
│                              btrfs/ i3/ mango/ rofi/ xmonad/ kitty/ clear-arch
│                              grub/ limine/ refind/ (aspecto del menú de arranque)
│                              lightdm/ (tema de la pantalla de inicio de sesión)
│                              plymouth/ (animaciones)
└── obsoleto/                  Instalador anterior completo y la simulación
```

`data/config/` (pacman.conf, bashrc, sudoers, zshrc) sigue donde estaba; los
scripts lo llaman `ARCRIS_DATOS`. La carpeta `data/bash/config/` es `ARCRIS_CONFIG`.

**Quien empaquete el programa debe copiar `data/bash` entero, con sus subcarpetas.**

### Diferencias con la estructura que se propuso

- `disco/btrfs.sh` es un archivo aparte (antes iba dentro de `disco/comun.sh`).
- `lib/teclado.sh` guarda `configurar_teclado` (250 líneas) en vez de meterla en el paso 10.
- `i3/` y `mango/` siguen siendo zip, como se decidió.
- `obsoleto/` guarda los archivos antiguos enteros, no trozos sueltos.

### El "resultado del particionado"

`disco/automatico.sh` y `disco/manual.sh` dejan rellenas unas variables
(documentadas al principio de `disco/comun.sh`): `ROOT_FS`, `ROOT_SUBVOLUMEN`,
`ESP_MONTAJE`, `FS_EN_USO`, `USA_LVM`, `USA_CIFRADO`, `CRYPT_ROOT_UUID`,
`CRYPT_ROOT_NOMBRE`, `CRYPT_ROOT_SOBRE_LVM`, `ROOT_DISPOSITIVO`, `SWAP_RESUME`,
`SWAP_SIZE_MIB`, `CRYPTTAB_LINEAS`.

El resto del instalador (paquetes, initramfs, gestor de arranque, crypttab) solo
mira ahí. Por eso ya no hay ramas del tipo «si es manual / si es automático»
fuera de `disco/`.

---

## 2. Catálogo de variables

Recogido del código C (todas las llamadas que escriben variables) y de dos
`variables.sh` reales: el tuyo y el que genera el programa recién abierto.

| Variable | Valores | Cuándo existe |
|---|---|---|
| `KEYBOARD_LAYOUT`, `KEYMAP_TTY`, `TIMEZONE`, `LOCALE` | texto (`LOCALE` ya trae `.UTF-8`) | siempre |
| `SELECTED_DISK` | `/dev/sda`… | siempre |
| `PARTITION_MODE` | `auto` \| `manual` | siempre |
| `FILESYSTEM_TYPE` | `ext4` \| `btrfs` \| `xfs` | siempre |
| `HOME_PARTITION` | `no` \| `subvolume` \| `partition` | siempre |
| `ROOT_SIZE`, `SWAP_CUSTOM_SIZE` | entero, en **GB** | siempre |
| `SWAP_TYPE` | `zram` \| `half` \| `equal` \| `custom` \| `none` | siempre; solo se usa en particionado automático (en manual no se añade zram ni swap: solo lo diseñado en el editor) |
| `ENCRYPTION`, `ENCRYPTION_KEY` | `true`/`false`, clave | siempre |
| `USER`, `PASSWORD_USER`, `PASSWORD_ROOT`, `HOSTNAME` | texto | al pasar por la página de usuario |
| `INSTALLATION_TYPE` | `TERMINAL` \| `DESKTOP` \| `WINDOW_MANAGER` | siempre |
| `DESKTOP_ENVIRONMENT` | `GNOME` `KDE` `XFCE4` `BUDGIE` `CINNAMON` `LXDE` `LXQT` `COSMIC` `MATE` `CUTEFISH` `UKUI` `PANTHEON` `ENLIGHTENMENT` | al elegir escritorio |
| `WINDOW_MANAGER` | `HYPRLAND` `MIST` `NIRI` `SWAY` `MANGO` `DWL` `DWM` `I3WM` `BSPWM` `QTITLE` `AWESOME` `XMONAD` `OPENBOX` | al elegir gestor de ventanas |
| `SELECTED_KERNEL` | `linux` `linux-hardened` `linux-lts` `linux-rt-lts` `linux-zen` | siempre |
| `DRIVER_VIDEO` | `Open Source` `nvidia-open` `nvidia-open-lts` `nvidia-open-dkms` `nvidia-580xx-dkms` `nvidia-470xx-dkms` `nvidia-390xx-dkms` `mesa-amber` `Máquina Virtual` | siempre |
| `DRIVER_AUDIO` | `Alsa Audio` `pipewire` `pulseaudio` `Jack2` | siempre |
| `DRIVER_WIFI` | `Ninguno` `Open Source` `broadcom-wl` `Realtek` | siempre |
| `DRIVER_BLUETOOTH` | `Ninguno` `bluetoothctl (terminal)` `blueman (Graphical)` | siempre |
| `BOOTLOADER` | `grub` `refind` `systemd-boot` `limine` | siempre |
| `SYSTEM_SHELL` | `bash` `dash` `ksh` `fish` `zsh` | siempre |
| `DISPLAY_MANAGER` | `auto` `sddm` `lightdm` `atrium` `ly` `lemurs` | siempre |
| `PLYMOUTH` | `none` `classic` `arch` `darwin` | siempre |
| `INSTALL_YAY`, `INSTALL_PARU`, `INSTALL_FLATPAK` | `true`/`false` | siempre |
| `REPOS_CHAOTIC_AUR`, `REPOS_ARCHLINUXCN`, `REPOS_CACHYOS` | `true`/`false` | siempre |
| `REPOS_MIRROR_MODE`, `REPOS_MIRROR_CUSTOM` | `auto` \| `manual`, texto | siempre |
| `ESSENTIAL_APPS_ENABLED` | `true` | siempre |
| `FILESYSTEMS_ENABLED`, `COMPRESSION_ENABLED`, `VIDEO_CODECS_ENABLED` | `true`/`false` | al guardar Aplicaciones base |
| `UTILITIES_ENABLED`, `UTILITIES_APPS` | `true`/`false`, lista | siempre / al elegir utilidades |
| `PROGRAM_EXTRA`, `EXTRA_PROGRAMS` | `true`/`false`, lista | al escribir programas extra |
| `MANUAL_*` | ver cabecera de `disco/manual.sh` | al usar el editor de particiones |

`install.sh` da un valor por defecto a todas las que pueden faltar y se detiene
con un mensaje claro si falta alguna obligatoria (disco, usuario, contraseña,
equipo, zona horaria, idioma, teclado).

---

## 3. Los 28 problemas: qué se hizo con cada uno

| # | Problema | Estado |
|---|---|---|
| 1 | Cifrado sin teclado en el arranque | **Hecho.** `keyboard keymap consolefont` siempre (`pasos/04-sistema.sh`) |
| 2 | Reintentos sin fin y fallos ignorados | **Hecho.** Límite de 30, no reintenta lo que no existe, resumen al final, `esencial` para lo imprescindible |
| 3 | Particionado automático sin control de errores | **Hecho.** Cada orden de disco detiene si falla; validación de tamaños en MiB antes de borrar |
| 4 | Repetir tras un fallo | **Hecho.** `liberar_disco` desmonta y cierra LVM y LUKS siempre |
| 5 | Particionado manual incompatible | **Hecho.** `disco/manual.sh` nuevo |
| 6 | Extras ignorados | **Hecho.** Cuatro gestores de arranque, gestor de inicio, yay, paru, Flatpak |
| 7 | `broadcom-wl` | **Hecho.** `broadcom-wl-dkms` |
| 8 | Paquetes que no existen | **Hecho.** `kgamma` quitado de KDE (solo servía en X11 y ya no está en los repos) |
| 9 | NetworkManager + dhcpcd, NTP | **Hecho.** Solo NetworkManager y `systemd-timesyncd` |
| 10 | zswap no se desactivaba | **Hecho.** `zswap.enabled=0` va en los parámetros del kernel de cualquier gestor |
| 11 | `read` esperando Enter | **Hecho.** Quitado |
| 12 | Arranque dual UEFI | **Hecho.** No se borran entradas ajenas; el cargador por defecto solo se escribe si no pisa otro |
| 13 | `mango.zip` | **Hecho como se decidió:** contenido intacto, rutas con `ARCRIS_CONFIG` |
| 14 | Usuario creado, borrado y recreado | **Hecho.** Una sola creación; el sudo temporal se quita aunque la instalación aborte |
| 15 | `$user` vacío | **Hecho** |
| 16 | Locale del live duplicado | **Hecho** |
| 17 | Nombre de partición solo NVMe | **Hecho.** `p` si el disco termina en número |
| 18 | `rootflags=subvol=@` y snapshots de grub-btrfs | **Sin tocar.** Hay que comprobarlo en la máquina virtual |
| 19 | VMware con `vboxservice`; audio | **Hecho.** Se añade `open-vm-tools` y `vmtoolsd` |
| 20 | Órdenes sin efecto en chroot | **Hecho.** Hyprland, LightDM, DWL, `localectl` |
| 21 | Cierre de la instalación | **Hecho.** Desmonta y cierra el disco al terminar |
| 22 | Código sin uso | **Hecho.** En `obsoleto/` |
| 23 | Rutas fijas | **Hecho.** `ARCRIS_DIR`, `ARCRIS_CONFIG`, `ARCRIS_DATOS`, `ARCRIS_FONDO` |
| 24 | Esperas y `clear` | **Hecho.** Sin `clear`; `pausa` vale 0 salvo `ARCRIS_PAUSA` |
| 25 | Paquetes oficiales instalados con yay | **Sin tocar.** Funciona; solo es más lento |
| 26 | Progreso | **Hecho.** `lib/progreso.sh` |
| 27 | `sed` de fstab que no coincidían; `grep -c` | **Hecho.** Quitados y corregido |
| 28 | Bloques repetidos | **Parcial.** LightDM (7 veces) es una función; las bases de X.org también. Los bloques NVIDIA siguen repetidos |

Encontrado y corregido por el camino:

- **`git` no se instalaba antes de compilar yay.** El instalador anterior clonaba
  yay de AUR antes de instalar `git` en el sistema nuevo. Ahora `git` va primero
  y es imprescindible.
- **Cada paquete esperaba 3 segundos y borraba la pantalla** aunque hubiera
  internet. Quitado.
- Si yay no llega a instalarse, los paquetes de AUR se apuntan como fallidos de
  inmediato en vez de reintentar 30 veces cada uno.

---

## 4. Cómo funciona cada parte nueva

### Particionado manual (`disco/manual.sh`)

1. **Valida todo antes de tocar el disco**: raíz única, EFI en UEFI, tabla MBR en
   BIOS, tamaño del disco igual al del diseño, claves de cifrado, y que con la
   raíz cifrada haya dónde guardar los kernels.
2. **Tabla**: `full` borra todo y crea la tabla; `partial` borra las de
   `MANUAL_DELETE_PARTITIONS` (de mayor a menor) y crea las nuevas; `no` no toca
   la tabla. Una partición conservada que se agrandó se estira con `resizepart`.
3. **Volúmenes**: LUKS en las particiones marcadas, grupo LVM con sus volúmenes
   lógicos, LUKS en los volúmenes lógicos marcados.
4. **Formatea** solo lo marcado `formatear=yes`.
5. **Monta** la raíz y luego el resto, del punto de montaje más corto al más largo.

Detalles:

- El primer MiB del disco es de la tabla: una partición que empieza en 0 se crea en 1MiB.
- Cada partición lógica empieza 1MiB después de lo que dice el editor (cabecera EBR).
- Una partición que llega al final del disco se crea hasta `100%`.
- El número real de cada partición nueva se averigua mirando cuál aparece después
  de crearla; no se confía en el número previsto.
- Raíz btrfs formateada: subvolúmenes `@`, `@var_log` y `@home` (este último solo
  si `/home` no va en otra partición), igual que el automático.
- **Raíz cifrada sin `/boot`**: en UEFI, si la partición EFI mide al menos 300MiB
  se monta en `/boot` en lugar de `/boot/efi`. Si no, se detiene antes de empezar.
- Lo mismo se hace cuando el gestor de arranque es systemd-boot o Limine.
- **BIOS + Limine**: si la partición `/boot` del diseño se va a formatear y no es FAT32, se
  formatea en FAT32 (`_manual_adaptar_boot`), porque Limine solo lee FAT. Si `/boot` se conserva
  sin formatear, se instala GRUB y se avisa.

Combinaciones de cifrado admitidas para la raíz:

| Raíz | Arranque |
|---|---|
| Partición cifrada | `encrypt` |
| Volumen lógico en un grupo cuya única partición está cifrada | `encrypt lvm2` |
| Volumen lógico cifrado en un grupo sin cifrar | `lvm2 encrypt` |
| Grupo con varias particiones y alguna cifrada, o dos capas de cifrado | **No admitido**: se detiene con explicación |

Los demás volúmenes cifrados (`/home`, swap…) van a `/etc/crypttab` y systemd
pide su clave al arrancar.

### Particionado automático (`disco/automatico.sh`)

Mismas órdenes que antes, más un caso nuevo: **BIOS + Limine** crea una partición
`/boot` FAT32 de 512MiB, porque Limine solo lee FAT.

### Gestores de arranque (`arranque/`)

- **GRUB**: igual que antes. Usa `--efi-directory=$ESP_MONTAJE`, así que funciona
  con la EFI en `/boot` o en `/boot/efi`.
- **systemd-boot** (UEFI): `bootctl install`, entrada en `loader/entries/arch.conf`.
- **rEFInd** (UEFI): `refind-install` y `refind_linux.conf` con los parámetros correctos.
- **Limine** (UEFI y BIOS): copia el cargador, `limine.conf` en `/boot/limine/`.
- Si el gestor elegido no puede funcionar (rEFInd o systemd-boot en BIOS;
  systemd-boot o Limine sin `/boot` en FAT32) **se instala GRUB y se avisa**.
- os-prober solo se usa con GRUB.
- **Nombre del sistema.** En todos los menús el sistema se llama «Arch Linux»
  (Arcris es solo el instalador): entradas de Limine, títulos de systemd-boot y de
  `refind_linux.conf`, y la entrada UEFI «Arch Linux (Limine)». GRUB ya lo llamaba así.

### Aspecto de GRUB (`arranque/grub-aspecto.sh`)

Lo carga `grub.sh` justo antes de generar `grub.cfg`. Es decoración: si algo falla
se avisa y GRUB queda con su menú de texto.

- **Tema.** `config/grub/` trae el tema de Arcris en dos tamaños, `arcris-1080p` y
  `arcris-2k` (GRUB no agranda letras ni iconos con la resolución). Se copia uno a
  `/boot/grub/themes/arcris` y se pone `GRUB_THEME`. El de 2K se usa en UEFI cuando la
  pantalla mide 1440 de alto o más (`/sys/class/graphics/fb*/virtual_size`); en ese
  caso y en cualquier UEFI con resolución conocida, `GRUB_GFXMODE` pasa a ser
  `ANCHOxALTO,auto`. En BIOS se deja el `GRUB_GFXMODE` de serie.
  El tema no lleva logo (a baja resolución tapaba el menú) y el menú mide lo mismo en
  píxeles en cualquier pantalla, para que los nombres no se corten cuando GRUB arranca
  a 640x480 u 800x600, como pasa en algunas máquinas con BIOS.
- **Entradas.** `GRUB_DISABLE_BOOTNEXT=true` quita las entradas «(EFI BootNext)» que
  añade `/etc/grub.d/31_efi_bootnext`. «Advanced options» y «UEFI Firmware Settings»
  se quedan.
- **Iconos.** El tema pone icono según la clase de la entrada, y GRUB solo se la da
  a la del sistema. `/usr/local/bin/arcris-grub-iconos` añade `--class advanced` y
  `--class uefi-firmware` en `/etc/grub.d/10_linux` y `30_uefi-firmware`; un hook de
  pacman (`/etc/pacman.d/hooks/arcris-grub-iconos.hook`) lo repite al actualizar `grub`.

Los temas se generan con `tools/grub-temas/generar.py` y se capturan arrancando GRUB
de verdad en QEMU con `tools/grub-temas/capturar.sh`.

### Aspecto de Limine, rEFInd y systemd-boot

Decidido el 22 de diciembre de 2026, a juego con el tema de GRUB (mismo gris, letras
claras, azul de Arch) y sin logo. Es decoración: si falta la carpeta o falla una copia
se avisa y el gestor queda con su aspecto de serie.

- **Limine** (`arranque/limine.sh`, BIOS y UEFI). Su menú es una terminal de texto: no
  tiene iconos. `config/limine/arcris/` trae `aspecto.conf` (fondo, colores y el título
  «Arch Linux») y `fondo.png`. El script copia el fondo a `/boot/limine/` y escribe las
  líneas de `aspecto.conf` al principio de `limine.conf`, antes de la primera entrada.
  Cada entrada lleva además una descripción (`comment: Kernel linux-zen`). El fondo va
  centrado y acaba en el color liso de relleno, así que sirve para cualquier resolución
  (Limine agranda la letra solo a partir de 2560x1440): no hacen falta dos tamaños.
- **rEFInd** (`arranque/refind.sh`, solo UEFI). `config/refind/` trae el tema en dos
  tamaños, `arcris-1080p` y `arcris-2k` (rEFInd no agranda iconos ni letra). Se elige por
  el alto de la pantalla (`arranque_pantalla`, en `arranque/comun.sh`, la misma función
  que usa GRUB): 2K desde 1440. Se copia a `EFI/refind/themes/arcris` (y a `EFI/BOOT`
  si rEFInd quedó también como cargador por defecto) y se activa añadiendo
  `include themes/arcris/theme.conf` al final de `refind.conf`. Además se copia el icono
  de Arch como `/boot/vmlinuz-<kernel>.png`: sin él, cuando `/boot` es la partición EFI,
  rEFInd no sabe que el kernel es de Arch y pone el icono genérico de Linux.
  El tema muestra apagar, reiniciar y firmware; `showtools` lleva 12 nombres a propósito,
  porque rEFInd 0.14 solo sustituye las primeras posiciones de su lista por defecto.
  **Que no se liste a sí mismo.** Cuando el script copia rEFInd también como cargador por
  defecto (`EFI/BOOT`), el que arranca encuentra la otra copia y la pone en el menú como
  un sistema más (comprobado en QEMU arrancando por las dos vías). Por eso se añaden a los
  dos `refind.conf` las líneas `dont_scan_dirs +,<GUID>:/EFI/BOOT` y
  `dont_scan_files +,<GUID>:/EFI/refind/refind_x64.efi`, con el GUID de la partición EFI:
  la exclusión vale solo para esa partición, porque en otros discos `EFI/BOOT` es por
  donde arrancan los USB y otros sistemas. En un disco MBR no hay GUID: se excluye solo
  `refind_x64.efi` por su nombre y la copia de `EFI/BOOT` puede salir como «Fallback boot
  loader». Si `EFI/BOOT` es de otro sistema no se copia rEFInd ni se excluye nada.
- **systemd-boot** (`arranque/systemd-boot.sh`, solo UEFI). No tiene temas (menú de texto
  con colores fijos); se cambió el comportamiento: `timeout 5`, `console-mode auto`
  (antes `max`, que deja la letra diminuta en pantallas de mucha resolución) y
  `auto-reboot yes` / `auto-poweroff yes`, que añaden reiniciar y apagar al menú.

Los archivos de `config/limine` y `config/refind` se generan con
`tools/arranque-temas/generar.py`; `tools/arranque-temas/capturar.py` arranca cada gestor
de verdad en QEMU (sin tocar ningún disco) y guarda la pantalla. Como `limine` y `refind`
no hacen falta en el equipo, se pueden tener en una raíz temporal y pasarla con
`RAIZ_ARRANQUE`.

### Plymouth (`arranque/plymouth.sh`)

Se elige en Extras (`PLYMOUTH`). Con `none` no pasa nada; con cualquier otro valor
aparece un paso más en la lista, «Instalando la animación de arranque», justo antes
del último (`preparar_pasos` en `lib/progreso.sh`).

- `classic`: Plymouth con el tema que trae de serie.
- `arch`: tema `arcris-puntos` (logo de Arch con su nombre y tres puntos que laten por turnos).
- `darwin`: tema `arcris-circulo` (logo de Arch en blanco y un círculo de carga).

Los dos temas de Arcris vienen con el instalador en `config/plymouth/` (se generan con
`tools/plymouth-temas/generar.py`): no se descarga nada. Se dibujan en proporción a la
pantalla y piden la clave de cifrado dentro de la animación.

El paso instala `plymouth`, copia el tema a `/usr/share/plymouth/themes/` y lo activa con
`plymouth-set-default-theme`. Después añade el hook `plymouth` detrás de `udev` (antes
de `encrypt`, para que la clave se pida dentro de la animación) y `kms` detrás de
`modconf`, y regenera el initramfs. Con el driver propietario de NVIDIA no se añade
`kms`; en su lugar el arranque lleva `plymouth.use-simpledrm`.

Los parámetros `quiet splash` los pone el gestor de arranque en el paso 5, pidiéndolos
a `kernel_parametros_plymouth` (`arranque/comun.sh`): solo dependen de lo elegido.

Plymouth es opcional: si falla el paquete, el tema o `mkinitcpio`, se avisa, se vuelve
a los hooks de antes si hace falta y la instalación continúa.

### Gestor de inicio (`escritorios/comun.sh`)

Con `auto` no se hace nada. Con otro valor se instala el elegido, **se desactiva
el servicio del que trae el escritorio sin desinstalarlo** y se activa el nuevo.
En instalación solo terminal solo se admiten `ly` y `lemurs`.

### Fondo de pantalla (`ARCRIS_FONDO`, `lib/comun.sh`)

`copiar_fondo` lo usan LightDM (slick-greeter) y varios escritorios y gestores de ventanas.
El fondo se toma del LiveCD de Arcris (`/home/arcris/.config/xfce4/backgroundarch.jpg`) y,
si no existe (LiveCD oficial de Arch), del propio programa: `data/img/backgroundarch.jpg`,
que es la misma imagen. Antes, desde el LiveCD oficial no se copiaba ningún fondo.

### Lemurs con los colores de Arcris (`configurar_lemurs_tema`, `escritorios/comun.sh`)

Decidido el 25 de diciembre de 2026. Cuando se elige **Lemurs en Extras**, se instala con
el gris de `backgroundarch.jpg` de fondo y el azul de Arch de realce.

- Lemurs (0.4, repositorios oficiales) dibuja en la consola de texto y solo deja cambiar
  colores y textos: **ni imagen de fondo ni dibujos** (no tiene nada como los `.dur` de Ly).
- El tema es `config/lemurs/arcris/`: `ajustes.conf` (los valores de
  `/etc/lemurs/config.toml` que cambia, cada uno con su sección), `colores.sh` y
  `10-arcris-colores.conf`.
- Lemurs exige que `config.toml` tenga todas sus opciones, así que no se sustituye: el
  script cambia esos valores en el que trae el paquete, cada uno dentro de su sección (el
  archivo repite nombres de clave en varias). Si alguno no está donde se espera, no toca
  nada. Guarda el original en `config.toml.antes-de-arcris`.
- Colores exactos: los dos propios del tema no están entre los 16 de la consola.
  `colores.sh` los pone en las casillas 0 y 14, solo en la consola de Lemurs (tty2). Lo
  ejecuta un añadido al servicio (`/etc/systemd/system/lemurs.service.d/`), que arranca
  Lemurs igualmente si el guion falta. Sin él, el tema se ve con negro y cian.
- Esos dos colores siguen puestos en tty2 hasta reiniciar (Lemurs no tiene dónde
  quitarlos al iniciar sesión): una sesión de consola abierta desde Lemurs vería el negro
  gris muy oscuro y el cian claro azul. Se quita con `printf '\033]R'`.
- El escritorio seleccionado va sin subrayar: la consola de Linux no subraya, pinta la
  letra de otro color.

### Ly con el dibujo de backgroundarch.jpg (`configurar_ly_tema`, `escritorios/comun.sh`)

Decidido el 25 de diciembre de 2026. Cuando se elige **Ly en Extras**, se instala con el
dibujo de `backgroundarch.jpg` en la esquina de abajo a la derecha de la pantalla, fuera de
su cuadro, y con los colores exactos de la imagen.

- Ly (1.4, repositorios oficiales) dibuja en la consola de texto: **no puede poner una
  imagen**. Sí admite un dibujo hecho con caracteres de colores (archivo `.dur`). El tema,
  `config/ly/arcris/`, lo genera `tools/ly-tema/generar.py` a partir de la imagen: cada
  celda de la consola hace de dos píxeles con los caracteres de medio bloque (▀ ▄ █), que
  la letra de consola del instalador (`lat9w-16`) tiene.
- Colores: la consola de Linux tiene 16, pero deja cambiar cuáles son. `inicio.sh` (lo
  ejecuta Ly al arrancar y al cerrar una sesión) pone el gris de la imagen como fondo y los
  cinco colores del dibujo; `entrar.sh` (al iniciar sesión) devuelve la consola a los
  suyos.
- Cinco tamaños de dibujo, de 124 a 48 columnas (`fondo-<ancho>.dur`). El script elige
  según la pantalla del equipo (`pantalla_tamano`, que pasa a `lib/comun.sh`;
  `arranque_pantalla` la llama): el mayor que no pase del 27 % del ancho de la consola (o
  el menor de todos), siempre que no toque el cuadro de Ly, que está en el centro. Lo
  copia como `/etc/ly/arcris/fondo.dur`. En 1920x1080 es el de 64 columnas; en 1366x768 y
  1024x768, el de 48. Si ninguno cabe (800x600) o no se sabe el tamaño, pone los colores
  sin dibujo.
- En los tamaños pequeños los marcianos no caben con su dibujo de 11x8 y van en una versión
  reducida de 7x5.
- Cambia en `/etc/ly/config.ini` solo las líneas de `ajustes.conf` y guarda el original
  en `config.ini.antes-de-arcris`.
- **Cuidado con dos cosas** (están comprobadas en el script antes de activar nada, y ante
  cualquier fallo se devuelve `config.ini` a como estaba): si Ly no puede leer el dibujo
  que tiene configurado, no arranca; y cada sesión se lanza a través de `entrar.sh`.
- Los gestores de ventanas, que traen Ly de serie con el gestor de inicio en
  «Automático», siguen con el aspecto de serie de Ly.

### Atrium con un tema oscuro (`configurar_atrium_tema`, `escritorios/comun.sh`)

Decidido el 25 de diciembre de 2026. Cuando se elige **Atrium en Extras**, se instala con
un tema oscuro propio y `backgroundarch.jpg` de fondo.

- En Atrium (https://github.com/kavau/atrium, AUR, versión 0.4.0) un tema es un archivo
  CSS, y el tema y el fondo se eligen con dos líneas de `/etc/atrium-greeter.conf`
  (`theme` y `background-image`).
- El tema es `config/atrium/arcris-oscuro.css`, escrito para Arcris a partir de la forma
  del tema «ghibli» que trae Atrium (tarjeta de esquinas muy redondas, usuarios con borde),
  en oscuro y con el azul de Arch. Licencia GPL-2.0-or-later, la de Atrium.
- El dibujo de `backgroundarch.jpg` está en el centro, justo donde Atrium pone la tarjeta.
  El tema amplía la imagen y la corre a la izquierda para que el dibujo quede al lado de
  la tarjeta; lo que la imagen deja sin cubrir se rellena con su mismo gris (`#21221d`).
  Quien ponga otra imagen de fondo debe borrar del tema las líneas `background-size` y
  `background-position` (está explicado dentro del archivo).
- El script copia el tema a `/usr/local/share/atrium/themes/` (fuera de la carpeta del
  paquete), el fondo a `/usr/share/backgrounds/` y añade las dos líneas al final de
  `/etc/atrium-greeter.conf`, quitando antes las que hubiera activas. El resto del archivo
  no se toca.
- **Reserva.** Si falta el tema o el archivo de configuración, se avisa y Atrium queda con
  su aspecto de serie. Si falta la imagen, se pone el tema sin fondo (mismo gris liso).

### SDDM con el tema Silent (`configurar_sddm_silent`, `escritorios/comun.sh`)

Decidido el 25 de diciembre de 2026. Cuando se elige **SDDM en Extras**, se instala con el
tema «Silent» (https://github.com/uiriansan/SilentSDDM, GPL-3.0) y su preajuste «nord», con
el logo de Arch Linux como icono de usuario.

- El tema viene con el instalador en `config/sddm/silent/` (1 MB): no se descarga nada al
  instalar. Lo prepara `tools/sddm-tema/generar.py` a partir de la versión 1.5.1 que
  publica su autor (comprueba su suma; el sha256 es el del paquete de AUR
  `sddm-silent-theme`). Solo lleva lo que usa «nord»: no van los otros preajustes ni sus
  fondos y vídeos (15 MB). El código del tema está sin modificar.
- Icono de usuario: el logo de Arch va en `faces/.face.icon` dentro del tema, que es donde
  SDDM busca la foto por defecto de un tema. Quien tenga foto propia (`~/.face.icon` o la
  de su cuenta en `/var/lib/AccountsService/icons`) ve la suya.
- El script instala lo que el tema necesita para cargar (`qt6-svg`, `qt6-virtualkeyboard`,
  `qt6-multimedia-ffmpeg`, `qt6-imageformats`), copia la carpeta a
  `/usr/share/sddm/themes/silent`, su letra (Red Hat Display) a
  `/usr/share/fonts/sddm-silent` y lo activa con un archivo propio,
  `/etc/sddm.conf.d/10-arcris-tema.conf` (tema y teclado en pantalla). No toca ningún
  archivo de configuración existente; para volver al tema de serie basta con borrarlo.
- **Reserva.** Si falta la carpeta del tema o no se puede instalar algo que necesita, se
  avisa y SDDM queda con su tema de serie, que funciona igual.
- Los escritorios que traen SDDM de serie (KDE, LXQt, Cutefish), con el gestor de inicio
  en «Automático», siguen con el tema que ya ponían. Si en KDE se cambia después el tema
  desde sus ajustes, manda lo que se elija ahí (`kde_settings.conf` se lee después).

### LightDM con el tema reactive (`configurar_lightdm_reactive`, `escritorios/comun.sh`)

Decidido el 24 de diciembre de 2026. Cuando se elige **LightDM en Extras**, se instala con
el greeter web `lightdm-webkit2-greeter` (repositorios oficiales) y el tema «reactive»
(https://github.com/gitneeraj/lightdm-webkit2-theme-reactive), en lugar de slick-greeter.

- El tema viene con el instalador en `config/lightdm/reactive/`: no se descarga ni se
  compila nada al instalar. Lo prepara `tools/lightdm-tema/generar.py` a partir de la
  versión 0.4.9 que publica su autor (comprueba su suma, la misma del paquete de AUR).
- Cambios sobre el tema original (decididos el 25 de diciembre de 2026):
  - Fondo y posición del cuadro de inicio: los del tema, sin tocar (el muro animado, cuadro
    en el centro). Ya no se usa `backgroundarch.jpg` como fondo del tema.
  - Siempre en modo oscuro: viene activado y el botón «Dark / Light» no se muestra.
  - Icono de usuario: el logo de Arch Linux en lugar de la silueta. Quien tenga foto propia
    en su cuenta ve la suya.
  - Los escritorios para elegir salen en una lista vertical con su nombre, sin iconos.
  - Hora y fecha en el centro de la barra de arriba: primero la hora, en formato de 12
    horas y sin segundos, y después la fecha («1 : 05 P.M.   25 Dec 2026»). De paso se
    arreglan dos fallos del reloj original:
    mostraba la fecha de UTC y no la del equipo (en América, de noche, salía la del día
    siguiente) y los minutos iban sin el cero.
  - **Arreglo de un fallo del tema original.** Tal como se publica, al pulsar el escritorio,
    el engranaje o el botón de apagado la pantalla queda en negro con el WebKit actual
    (webkit2gtk-4.1 2.54), sin forma de volver: el tema cambia la dirección de la página
    para pasar de una pantalla a otra. Ahora lleva la cuenta en memoria y no la cambia.
- El script instala el greeter, copia la carpeta a `/usr/share/lightdm-webkit/themes/reactive`,
  pone `webkit_theme = reactive` en `lightdm-webkit2-greeter.conf`, deja `backgroundarch.jpg`
  en `/usr/share/backgrounds` (solo como fondo que se puede elegir desde los ajustes del
  tema; si falta no pasa nada) y, lo último, pone `greeter-session=lightdm-webkit2-greeter`
  en `lightdm.conf`.
- **Reserva.** Si falta la carpeta del tema o el greeter no se puede instalar, se avisa y
  LightDM queda con slick-greeter como antes (`configurar_lightdm_slick`): nunca se queda
  sin pantalla de inicio.
- Los escritorios que traen LightDM de serie (XFCE, Cinnamon, MATE, Budgie, UKUI), con el
  gestor de inicio en «Automático», siguen con slick-greeter.
- Licencia del tema: MIT según la declara su autor en el paquete de AUR; el repositorio no
  trae archivo de licencia. Está anotado en `config/lightdm/reactive/ORIGEN.txt`.
- El greeter solo deja cargar archivos que estén realmente dentro de su carpeta de temas o
  de la de fondos (resuelve los enlaces).

Prueba: `tests/lightdm/probar.sh` (simulación) y `tests/lightdm/probar.sh --greeter`, que
arranca el greeter real con LightDM en modo de prueba dentro de una pantalla virtual y un
entorno aislado, sin instalar nada (necesita `RAIZ_LIGHTDM`, una raíz temporal con los paquetes).

### yay

Se instala siempre (lo necesita el instalador), como `yay-bin`: yay ya compilado, del
mismo autor, para no descargar Go ni compilarlo durante la instalación. En el paso 10
se desinstala si `INSTALL_YAY` no es `true`.

---

## 5. Pendiente

- **DWL no compila todavía.** El instalador instala `wlroots0.20` (decidido), pero
  el repositorio de DWL que se clona es la versión 0.8-dev y pide `wlroots-0.19`
  en su `config.mk`. Hasta que ese repositorio se actualice a wlroots 0.20, la
  compilación de DWL fallará; el resto de la instalación continúa.
- **Punto 18**: comprobar si arrancar desde un snapshot de grub-btrfs funciona
  con `rootflags=subvol=@` en `/etc/default/grub`.
- **Microcódigo**: ni `intel-ucode` ni `amd-ucode` se instalan (tampoco antes).
  Los gestores de arranque nuevos ya lo cargan si existe.

Decidido el 22 de diciembre de 2026:

- `kgamma` se quita de KDE.
- Utilidades del programa que habían cambiado de nombre (`src/window_apps.c` y
  `data/window_apps.ui`):

  | Antes | Ahora | Dónde |
  |---|---|---|
  | `pycharm-community-edition-bin` | `pycharm` | AUR |
  | `intellij-idea-community-edition-bin` | `intellij-idea-oss` | repos oficiales |
  | `duckstation-preview-latest-bin` | `duckstation-qt-bin` | AUR |
  | `shadps4-qtlauncher-bin` | `shadps4-bin` | AUR |

---

## 6. Qué se comprobó y qué no

Comprobado, sin ejecutar nada real:

- Sintaxis de los 58 archivos.
- Paquetes: las 526 llamadas de instalación del instalador anterior siguen todas.
  Solo hay añadidos: `open-vm-tools`, `refind`, `limine`, `lemurs`, `ly` (pacman),
  `atrium`, `paru-bin`.
- Reintentos (10 casos), parada de `esencial`, parada sin internet.
- **Particionado manual y automático**, con órdenes simuladas y con el `parted`
  real sobre archivos de imagen (`tests/editor_particiones/`, apartado 6.1).
- Particionado automático simulado, 5 casos, con sus `MODULES`, `HOOKS` y
  parámetros del kernel.
- Archivo de progreso (`STEPS`, `STEP`, `DONE`).

### 6.1 Pruebas del particionado (`tests/editor_particiones/`)

Ninguna toca un disco. Hay que haber compilado antes (`ninja -C build`).

| Orden | Qué hace |
|---|---|
| `probar.sh [gestor]` | Simulación completa de 41 diseños manuales: `parted`, LVM, `cryptsetup`, `mkfs` y `mount` son falsos y se anotan las órdenes del instalador |
| `probar.sh --parted` | Los 36 diseños válidos se aplican con el **`parted` real** sobre un archivo de imagen vacío (sin root) |
| `probar.sh --auto` | 32 combinaciones del particionado **automático** con el `parted` real sobre un archivo de imagen |

Los diseños los genera `casos.c`, que incluye el código real del editor y lo
maneja con los mismos manejadores que disparan sus botones, desplegables y
arrastres: agregar partición, extendida, grupo LVM, volumen lógico, eliminar,
nueva tabla, cifrar, formatear, tamaños en MiB y GiB, deshacer, «agregar en el
hueco», arrastrar los bordes derecho e izquierdo, arrastrar el borde de una
lógica o de un volumen lógico, y reordenar.

Resultado (22 de diciembre de 2026):

- **Simulación:** 41 diseños, 0 fallos, con GRUB, systemd-boot, Limine y rEFInd.
  El editor y el instalador coinciden siempre: lo que el editor da por bueno se
  instala, y lo que bloquea, el instalador también lo rechaza antes de tocar el disco.
- **`parted` real, manual:** 36 diseños, 136 particiones comprobadas. Las 46
  conservadas quedaron exactamente donde estaban y el número que muestra el
  editor coincidió con el real en todas.
- **`parted` real, automático:** 32 combinaciones, 0 fallos.

Lo que salió de estas pruebas y se corrigió:

- **En MBR, pedir el final exacto del disco queda fuera del dispositivo** (el
  último sector es el anterior). Ahora lo que llega al final se pide como `100%`
  y una lógica que llega al final de su extendida acaba en su mismo sector.
- **`parted` añade una lógica nueva al final de la cadena de lógicas** aunque
  quede situada delante de otra. Si el instalador se fiara del número, una raíz
  nueva creada delante de `/home` se habría formateado encima de `/home`. Ahora
  cada partición se identifica por dónde empieza, y el editor muestra el número
  que de verdad tendrá.
- **Borrar una lógica movía las siguientes** y las dejaba sin conservar. Ahora
  queda un hueco dentro de la extendida, como con las primarias.
- **Una partición nueva podía crecer empujando a una conservada**, que perdía
  sus datos. Ahora solo crece hasta tocarla.
- **El instalador recorta una partición nueva** si pisaría a la siguiente
  conservada (por redondeos de MiB).

### 6.2 Modo de arranque y tipo de tabla

El instalador instala en el modo en que arrancó el LiveCD (`/sys/firmware/efi`):

| Arrancó en | Tabla | Automático | Manual |
|---|---|---|---|
| UEFI | GPT | sí | sí |
| BIOS | MBR | sí | sí |
| BIOS, disco de más de 2TiB | GPT + partición «BIOS boot» | sí (solo GRUB) | no: MBR usando los primeros 2TiB |
| UEFI con disco MBR | — | borra y crea GPT | **bloqueado** con explicación |
| BIOS con disco GPT | — | borra y crea MBR | **bloqueado** con explicación |

En un equipo que admite los dos modos, el usuario elige el modo al arrancar el
USB. Si el disco tiene una tabla del otro modo, el editor lo dice en su franja
y ofrece los dos caminos: crear la tabla que corresponde (se borra el disco) o
reiniciar el instalador en el otro modo para conservarlo. «Nueva tabla de
particiones» solo ofrece la tabla con la que el equipo puede arrancar.

Se descartó a propósito instalar en UEFI sobre un disco MBR: es posible, pero
un Windows ya instalado en ese disco arranca en BIOS y dejaría de aparecer en
el menú de arranque, que es la avería más habitual en arranque dual.

### 6.3 Cuándo deja el editor pulsar «Siguiente»

Solo cuando el diseño no tiene errores. Errores (bloquean, con su mensaje en la
franja): clave de cifrado inválida, nombre de grupo repetido, tabla que no casa
con el modo de arranque, dos particiones en el mismo punto de montaje, falta la
raíz, falta la EFI en UEFI, partición MBR que pasa de 2TiB, raíz cifrada sin
`/boot`, partición conservada con un sistema que no se puede montar.

Avisos (no bloquean): «se borrará todo el disco» y «solo se conservan las
marcadas».

**No comprobado: todo lo que necesita un sistema real.** En particular, por orden
de riesgo:

1. **systemd-boot, rEFInd y Limine**: escritos desde cero y nunca arrancados. En
   Limine, la clave `path:` de `limine.conf` es la de las versiones recientes;
   si la tuya es antigua puede pedir `kernel_path:`.
2. **Particionado manual más allá de la tabla**: la tabla ya está probada con
   `parted` real, pero formatear, LVM y montar no (necesitan root).
3. **Cifrado en modo manual** (las tres combinaciones de la tabla).
4. **Gestor de inicio** distinto del escritorio, sobre todo `atrium` y `lemurs`.
5. `bootctl install` y `refind-install` dentro de chroot.
6. Desinstalar yay al final.

## 7. Batería de pruebas sugerida para la máquina virtual

Automático, lo que ya funcionaba (para confirmar que nada se rompió):

| Firmware | Sistema | Home | Swap | Cifrado |
|---|---|---|---|---|
| UEFI | ext4 | no | zram | no |
| UEFI | btrfs | subvolume | half | no |
| BIOS | ext4 | partition | custom | no |
| UEFI | ext4 | partition | equal | sí |
| BIOS | btrfs | subvolume | none | sí |

Nuevo:

- Cada gestor de arranque en UEFI; GRUB y Limine en BIOS.
- Aspecto del menú: Limine (BIOS y UEFI) con fondo gris y título «Arch Linux»; rEFInd
  con sus iconos y el de Arch en el kernel; systemd-boot con «Reboot» y «Power Off».
- Manual: disco entero; conservando una partición; con LVM; con raíz cifrada.
- GNOME con LightDM, KDE con `ly`, un gestor de ventanas con SDDM.
- Repetir una instalación cifrada después de cancelarla a medias.
- Una instalación sin internet a mitad (desconectar la red de la máquina virtual).

Para acortar pruebas: `ARCRIS_MAX_INTENTOS=3` reduce los reintentos.

## 8. Comprobación de paquetes (22 de diciembre de 2026)

Contra `core`, `extra` y `multilib` descargados de un mirror de Arch y la API de AUR.

- **Con pacman o pacstrap (464):** todos existen.
- **Con yay o AUR (53):** todos existen. Seis están en repos oficiales:
  `lightdm`, `lightdm-slick-greeter`, `ly`, `mangowm`, `slock`, `wdisplays`.
- **Poco mantenidos en AUR** (pueden no compilar): huérfanos `mhwd-nvidia-390xx`
  y `mhwd-nvidia-470xx`; sin cambios desde hace más de dos años `alsi` (6),
  `brisk-menu`, `mate-tweak` (4), `nm-tray`, `obmenu-generator` (3), `wlogout`,
  `rtl8821cu-dkms-git` (3) y las familias NVIDIA 340xx, 390xx y 470xx;
  desactualizado `ttf-noto-emoji-monochrome`.
- **Utilidades del programa (125):** todas existen tras renombrar cuatro
  (apartado 5): 89 en repos oficiales y 36 en AUR. `android-studio` está marcado
  como desactualizado en AUR.
- Repetido al final del día con el instalador nuevo: 467 paquetes por pacman
  (todos en repos oficiales) y 56 por yay (6 en repos, 50 en AUR). Ninguno falta.
