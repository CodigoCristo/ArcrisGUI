# Arcris 2.0 🚀

<div align="center">
  <img src="data/img/Capturas/00-iso-arcris.png" alt="La ISO de Arcris recién arrancada, con el instalador abierto" width="800">

  **Instalador gráfico de Arch Linux**

  [![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0)
  [![GTK4](https://img.shields.io/badge/GTK-4.0-green.svg)](https://gtk.org/)
  [![Libadwaita](https://img.shields.io/badge/Libadwaita-1.0-purple.svg)](https://gitlab.gnome.org/GNOME/libadwaita)
  [![Arch Linux](https://img.shields.io/badge/Arch-Linux-1793D1.svg)](https://archlinux.org/)

  **📥 Descargar la ISO de Arcris**

  [![Google Drive](https://img.shields.io/badge/Google%20Drive-4285F4?style=for-the-badge&logo=googledrive&logoColor=white)](https://drive.google.com/drive/folders/1Jcgjpbpem3Gir171_45vvCmgg39p7mIs)
  [![SourceForge](https://img.shields.io/badge/SourceForge-FF6600?style=for-the-badge&logo=sourceforge&logoColor=white)](https://sourceforge.net/projects/arcrisgui/files/ISO/)
</div>

## 📋 Qué es

Arcris es un instalador gráfico para **Arch Linux**, hecho con GTK4 y Libadwaita.
Te lleva paso a paso (teclado, disco, usuario, escritorio, programas) y deja
instalado un Arch Linux normal: los mismos paquetes de los repositorios
oficiales, sin nada propio añadido al sistema. Arcris es solo el instalador.

Hay **dos formas de usarlo, y las dos instalan exactamente lo mismo**:

| | 💿 ISO oficial de Arch Linux | 💿 ISO de Arcris |
|---|---|---|
| Qué es | La ISO de [archlinux.org](https://archlinux.org/download/), sin tocar | El mismo Arch Linux, con el instalador Arcris ya dentro |
| Cómo se abre el instalador | Con una orden en la consola | Se abre solo al arrancar |
| Entorno gráfico | Lo prepara la orden (en memoria) | Ya lo trae |
| Para quién | Ya tienes la ISO de Arch o prefieres la oficial | Quieres arrancar y empezar |

## 🚀 Cómo usarlo

### Opción 1: desde la ISO oficial de Arch Linux

1. Arranca la [ISO oficial de Arch Linux](https://archlinux.org/download/).
2. Conéctate a internet. Por cable no hay que hacer nada; con Wi-Fi usa `iwctl`.
3. Escribe esta orden:

```bash
curl -fsSL https://raw.githubusercontent.com/CodigoCristo/ArcrisGUI/main/livecd.sh | bash
```

La orden instala en memoria lo mínimo para abrir una ventana, descarga la
última versión de Arcris (rama `main`), la compila y la abre. No toca tu disco: eso solo ocurre cuando pulsas
«Instalar Sistema» al final. El equipo (o la máquina virtual) necesita unos
4 GB de RAM, porque en una ISO todo lo que se instala vive en la memoria.

### Opción 2: con la ISO de Arcris

1. Descarga la ISO de Arcris desde
   [Google Drive](https://drive.google.com/drive/folders/1Jcgjpbpem3Gir171_45vvCmgg39p7mIs)
   o [SourceForge](https://sourceforge.net/projects/arcrisgui/files/ISO/).
2. Grábala en un USB o ponla en la unidad óptica de tu máquina virtual
   (64 bits, 4 GB de RAM o más).
3. Arranca. La sesión entra sola y el instalador se abre sin escribir nada.

La ISO de Arcris **es la ISO de Arch Linux** (el perfil oficial `releng`: mismos
paquetes, mismas herramientas) con esto encima:

- el instalador Arcris, que se abre solo;
- un escritorio ligero (openbox) con Firefox, terminal, editor de texto,
  una ventana para conectarse al Wi-Fi y otra para la resolución de pantalla;
- `arcris-rescate`, que monta un Arch Linux ya instalado (cifrado incluido) y
  entra como root para repararlo;
- una entrada en el menú de arranque para equipos con tarjeta NVIDIA.

Usuario de la ISO: `arcris`, contraseña `arcris`.

Si quieres construirla tú o usarla como plantilla para tu propia ISO, está
explicado en [iso/LEEME.md](iso/LEEME.md).

> Las capturas de esta página están hechas con la ISO de Arcris. Desde la ISO
> oficial de Arch Linux el instalador es el mismo y los pasos también.

### Siempre la última versión

Arranques desde la ISO oficial de Arch Linux o desde la ISO de Arcris, el
instalador comprueba al abrirse si hay una versión más nueva en este
repositorio. Si la hay y aceptas, la descarga entera (programa, scripts y
archivos de configuración), la compila y se reinicia con ella, sin que tengas
que hacer nada más. Una ISO de Arcris de hace meses instala así lo mismo que
una recién descargada.

## ✨ Qué puede instalar

- **Escritorios (13):** GNOME, KDE, XFCE4, Budgie, Cinnamon, LXDE, LXQt, COSMIC,
  MATE, Cutefish, UKUI, Pantheon y Enlightenment.
- **Gestores de ventanas (13):** Hyprland, Mist, Niri, Sway, Mango, DWL, DWM,
  i3, bspwm, Qtile, Awesome, Xmonad y Openbox.
- **Solo terminal (TTY)**, sin entorno gráfico.
- **Discos:** particionado automático en ext4, Btrfs o XFS, con `/home` aparte
  si quieres y cifrado de disco (LUKS + LVM); o particionado manual con un
  editor propio. Funciona en equipos UEFI y BIOS.
- **Kernel:** linux, linux-lts, linux-zen, linux-hardened o linux-rt-lts.
- **Drivers:** detecta la tarjeta gráfica, el sonido, el Wi-Fi y el Bluetooth y
  propone el driver adecuado (también en máquinas virtuales).
- **Arranque:** GRUB, Limine, rEFInd o systemd-boot, con su tema, y animación
  de arranque Plymouth opcional.
- **Gestor de inicio:** el que mejor combina con el escritorio elegido, o
  SDDM, LightDM, Ly, Lemurs o Atrium, cada uno con su tema.
- **Shell:** bash, zsh, fish, dash o ksh.
- **Programas:** navegadores, ofimática, desarrollo, juegos y más, por
  categorías y con buscador; además de `yay`, `paru` y Flatpak.

## 🎯 El proceso, paso a paso

Los pasos son los mismos tanto si arrancas desde la ISO oficial de Arch Linux
como desde la ISO de Arcris.

### 1. Bienvenida

<img src="data/img/Capturas/01-bienvenida.png" alt="Pantalla de bienvenida" width="600">

### 2. Sistema local

Teclado, zona horaria e idioma. Arcris los propone solo a partir de tu
conexión; puedes cambiarlos.

<img src="data/img/Capturas/02-sistema-local.png" alt="Teclado, zona horaria e idioma" width="600">

El botón «Probar» abre un teclado en pantalla con la distribución elegida. Cada
tecla que pulsas se ilumina, y hay un cuadro para escribir y comprobarla.

<img src="data/img/Capturas/03-teclado.png" alt="Visor de teclado" width="800">

### 3. Disco

Eliges el disco y cómo usarlo: borrarlo entero e instalar, o repartirlo a mano.

<img src="data/img/Capturas/04-disco.png" alt="Selección de disco" width="600">

| Opciones del particionado automático | Particionado manual |
|---|---|
| <img src="data/img/Capturas/05-disco-opciones.png" alt="Sistema de archivos y partición para /home" width="420"> | <img src="data/img/Capturas/06-particionado-manual.png" alt="Editor de particiones" width="460"> |
| Sistema de archivos (ext4, Btrfs, XFS), `/home` aparte y cifrado. | Crear, borrar y redimensionar particiones, puntos de montaje y volúmenes LVM. Lo que no tocas se conserva. |

### 4. Usuario

Nombre de usuario, contraseña y nombre del equipo.

<img src="data/img/Capturas/07-usuario.png" alt="Creación del usuario" width="600">

### 5. Escritorio

Solo terminal, un entorno de escritorio completo o un gestor de ventanas.

<img src="data/img/Capturas/08-escritorio.png" alt="Tipo de entorno" width="600">

Cada opción muestra una captura de cómo queda.

| Entornos de escritorio | Gestores de ventanas |
|---|---|
| <img src="data/img/Capturas/09-escritorio-de.png" alt="Selección de entorno de escritorio" width="440"> | <img src="data/img/Capturas/10-escritorio-wm-lista.png" alt="Lista de gestores de ventanas" width="440"> |

<img src="data/img/Capturas/11-escritorio-wm-mist.png" alt="Gestor de ventanas Mist seleccionado" width="600">

### 6. Sistema

Kernel, drivers, arranque, repositorios y programas. Todo viene con una
opción razonable ya marcada: puedes pulsar «Siguiente» sin abrir nada.

<img src="data/img/Capturas/12-sistema.png" alt="Página de sistema" width="600">

| Kernel | Drivers |
|---|---|
| <img src="data/img/Capturas/13-kernel.png" alt="Lista de kernels" width="440"> | <img src="data/img/Capturas/14-drivers.png" alt="Drivers detectados" width="440"> |

| Extras | Utilidades |
|---|---|
| <img src="data/img/Capturas/15-extras.png" alt="Gestor de arranque, shell, gestor de inicio, Plymouth y herramientas" width="380"> | <img src="data/img/Capturas/16-utilidades.png" alt="Programas por categorías" width="480"> |
| Gestor de arranque, shell, gestor de inicio, animación de arranque, `yay`, `paru` y Flatpak. | Programas por categorías, con buscador y contador de elegidos. |

### 7. Resumen

Todo lo elegido, antes de tocar el disco. Cada apartado se despliega para ver
el detalle.

<img src="data/img/Capturas/17-resumen.png" alt="Resumen de la configuración" width="600">

El apartado del disco enseña cómo está ahora y cómo quedará después de instalar.

<img src="data/img/Capturas/18-resumen-disco.png" alt="El disco antes y después de instalar" width="600">

### 8. Instalación

Hasta que no pulsas «Instalar Sistema» no se cambia nada en el disco. Durante
la instalación ves los pasos y el porcentaje, puedes pausarla y puedes abrir
el registro completo.

| Lista de pasos | Registro detallado |
|---|---|
| <img src="data/img/Capturas/19-instalando.png" alt="Progreso de la instalación" width="440"> | <img src="data/img/Capturas/20-instalando-registro.png" alt="Registro de la instalación en vivo" width="440"> |

### 9. Final

Apagar, reiniciar, salir o revisar el registro, que tiene buscador para
encontrar rápido cualquier aviso.

| Instalación terminada | Registro con buscador |
|---|---|
| <img src="data/img/Capturas/21-finalizado.png" alt="Instalación terminada" width="440"> | <img src="data/img/Capturas/22-registro.png" alt="Registro de la instalación con buscador" width="440"> |

Reinicia, retira la ISO (la de Arch Linux o la de Arcris, la que hayas usado) y
ya estás en tu Arch Linux.

## 📋 Requisitos

- **Equipo:** x86_64, UEFI o BIOS.
- **Memoria:** 4 GB de RAM o más, tanto con la ISO oficial de Arch Linux como
  con la ISO de Arcris.
- **Disco:** 20 GB o más.
- **Internet:** necesario; los paquetes se descargan durante la instalación.

## 🛠️ Para desarrolladores

Arcris está escrito en C (GTK4 + Libadwaita, Meson + Ninja). La instalación en
sí la hacen los scripts de `data/bash`.

### Compilarlo en un Arch Linux ya instalado

```bash
sudo pacman -S --needed base-devel meson ninja git gtk4 libadwaita vte4 libsoup3 udisks2 libxkbcommon
```

```bash
git clone https://github.com/CodigoCristo/ArcrisGUI.git
```

```bash
cd ArcrisGUI && meson setup build && ninja -C build
```

```bash
./build/src/arcris
```

> ⚠️ Es un instalador: «Instalar Sistema» borra el disco elegido. En tu equipo
> de trabajo úsalo solo para ver y probar la interfaz; las instalaciones de
> prueba, en una máquina virtual.

`./dev.sh help` lista los atajos de desarrollo (compilar, ejecutar, depurar,
limpiar).

### Estructura del proyecto

```
ArcrisGUI/
├── src/                 Código del programa (C)
│   ├── page*.c          Las páginas del instalador
│   ├── window_*.c       Ventanas de kernel, drivers, extras, utilidades…
│   └── partition_manual/  Editor de particiones
├── data/
│   ├── *.ui             Interfaces GTK
│   ├── bash/            Scripts que hacen la instalación
│   └── img/             Imágenes del programa y capturas de esta página
├── livecd.sh            Abre el instalador desde la ISO oficial de Arch Linux
├── iso/                 Construye la ISO de Arcris (ver iso/LEEME.md)
├── tests/               Pruebas del programa y de los scripts
├── tools/               Generadores de los temas (GRUB, Plymouth, Ly, SDDM…)
├── dev.sh               Atajos de desarrollo
└── meson.build
```

### Contribuir

1. Haz un fork y crea una rama para tu cambio.
2. Compila y prueba. Si tocas los scripts de instalación, prueba una
   instalación completa en una máquina virtual, desde la ISO oficial de Arch
   Linux o desde la ISO de Arcris.
3. Abre un Pull Request. Si cambias la interfaz, añade capturas.

## 🐛 Problemas frecuentes

**La orden `curl` falla en la ISO oficial de Arch Linux.** Casi siempre es la
conexión: comprueba con `ping archlinux.org`. Con Wi-Fi, conéctate antes con
`iwctl`.

**La ventana se ve muy pequeña o muy grande.** En la ISO de Arcris, la barra
inferior tiene un botón para cambiar la resolución de pantalla.

**No aparece mi disco.** Pulsa el botón de recargar de la página de disco.

**Algo falló durante la instalación.** Abre «Ver registro», busca `error` y
adjunta una captura al abrir la incidencia.

## 📄 Licencia

GPL v3. Texto completo en <https://www.gnu.org/licenses/gpl-3.0.html>.

## 🙏 Agradecimientos

- [Arch Linux](https://archlinux.org/)
- [GTK](https://gtk.org/) y [Libadwaita](https://gitlab.gnome.org/GNOME/libadwaita)
- Ezarcher, por las plantillas del ISO live de Arch Linux

## 📞 Soporte

- 🐛 [Incidencias](https://github.com/CodigoCristo/ArcrisGUI/issues)
- 💬 [Discusiones](https://github.com/CodigoCristo/ArcrisGUI/discussions)

---

<div align="center">
  <sub>Arcris es el instalador; el sistema que instala es Arch Linux.<br>
  Úsalo desde la ISO oficial de Arch Linux o descarga la ISO de Arcris.</sub>
</div>
