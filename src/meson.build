
gtkdep = dependency('gtk4')
glib_dep = dependency('glib-2.0')
gio_dep = dependency('gio-2.0')
adwaita = dependency('libadwaita-1', version: '>= 1.5')
#adwaita = dependency('libadwaita-1', version: '= 1.8.0')
libsoup = dependency('libsoup-3.0', required: true)
udisks2 = dependency('udisks2', required: true)
vte_dep = dependency('vte-2.91-gtk4', required: true)
# Visor de teclado propio: símbolos de cada distribución (ya vienen con GTK4)
xkbcommon = dependency('xkbcommon', required: true)
xkbregistry = dependency('xkbregistry', required: true)
# Buscador del registro de la instalación: opciones de búsqueda de VTE (ya lo trae VTE)
pcre2 = dependency('libpcre2-8', required: true)


# Commit de git del que sale el programa: queda grabado dentro del binario y
# se revisa en cada compilación (ninja), no solo al configurar.
commit_h = vcs_tag(
  command: ['git', '-C', meson.project_source_root(), 'rev-parse', 'HEAD'],
  fallback: 'desconocido',
  input: 'commit.h.in',
  output: 'commit.h',
)

# Incluir `arcris_resources_dep` directamente desde el ámbito global
executable('arcris',
  [
    commit_h,
    'main.c',
    'window.c',
    'carousel.c',
    'close.c',
    'about.c',
    'page1.c',
    'page2.c',
    'keyboard_view.c',
    'page3.c',
    'page4.c',
    'page5.c',
    'page6.c',
    'page7.c',
    'disk_preview.c',
    'page8.c',
    'process_tree.c',
    'page9.c',
    'log_viewer.c',
    'page10.c',
    'window_kernel.c',
    'window_hardware.c',
    'window_extras.c',
    'window_system.c',
    'window_program_extra.c',
    'window_apps.c',
    'window_repos.c',
    'window_disk.c',


    'config.c',
    'disk_manager.c',
    'partition_manual/partition_manual.c',
    'partition_manual/pe-window.c',
    'partition_manual/pe-partition-bar.c',
    'variables_utils.c',
    'i18n.c'
  ],
  include_directories : include_directories('.', 'partition_manual'),
  dependencies : [gtkdep, glib_dep, gio_dep, adwaita, libsoup, udisks2, vte_dep, xkbcommon, xkbregistry, pcre2, arcris_resources_dep],
  install : true,
  install_dir : get_option('bindir')
)
