GNOME Panel XApp Status Applet

This repository contains the GNOME Panel module that provides XApp status
icons based on Linux Mint XApp (https://github.com/linuxmint/xapp).

Build with Meson:

meson setup build && ninja -C build

Build Debian package:

dpkg-buildpackage -us -uc

