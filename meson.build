project('gnome-panel-xapp-status', 'c',
  version : '0.1',
  license : 'GPL-3.0-or-later',
  meson_version : '>=0.56.0'
)

pkg = import('pkgconfig')

top_inc = include_directories('.')

cdata = configuration_data()
cdata.set_quoted('GETTEXT_PACKAGE', 'gnome-panel-xapp-status-applet')
cdata.set_quoted('PACKAGE_VERSION', meson.project_version())
cdata.set('ENABLE_DEBUG', 0)

configure_file(input : 'config.h.in', output : 'config.h', configuration : cdata)

glib_dep = dependency('glib-2.0')
gio_dep = dependency('gio-2.0')
gtk3_dep = dependency('gtk+-3.0')
gmodule_dep = dependency('gmodule-2.0')
libxapp_dep = dependency('xapp', required: true)

gnome_panel_dep = dependency('libgnome-panel-4', required: false)
if not gnome_panel_dep.found()
  gnome_panel_dep = dependency('libgnome-panel', required: true)
endif

gnome_panel_module = shared_module(
  'org.gnome.gnome-panel.xapp-status',
  ['gnome-xapp-status-applet.c'],
  include_directories: [top_inc],
  dependencies: [glib_dep, gio_dep, gtk3_dep, gmodule_dep, libxapp_dep, gnome_panel_dep],
  c_args: [
    '-DLOCALEDIR="' + join_paths(get_option('prefix'), get_option('localedir')) + '"',
    '-DG_LOG_DOMAIN="xapp-gnome-status-applet"',
  ],
  install: true,
  install_dir: join_paths(gnome_panel_dep.get_variable(pkgconfig: 'libdir'), 'gnome-panel', 'modules')
)
