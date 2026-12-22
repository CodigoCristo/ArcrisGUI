gnome = import('gnome')

resources = gnome.compile_resources(
  'partition-editor-resources',
  'partition-editor.gresource.xml',
  source_dir: '.',
  c_name: 'pe'
)

sources = [
  'main.c',
  'pe-application.c',
  'pe-window.c',
  'pe-partition-bar.c',
  resources,
]

executable('partition-editor', sources,
  dependencies: [gtk_dep, adwaita_dep],
  install: true)
