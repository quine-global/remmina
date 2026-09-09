# Remmina - The GTK+ Remote Desktop Client
#
# Copyright (C) 2011 Marc-Andre Moreau
# Copyright (C) 2014-2015 Antenore Gatta, Fabio Castelli, Giovanni Panozzo
# Copyright (C) 2016-2023 Antenore Gatta, Giovanni Panozzo
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 51 Franklin Street, Fifth Floor,
# Boston, MA  02110-1301, USA.

include(FindPackageHandleStandardArgs)

# For GTK4, we need the GLib-only variant (no GTK dependency).
# The GTK3-dependent variants (ayatana-appindicator3-0.1, appindicator3-0.1)
# cannot be used because they require GtkMenu which does not exist in GTK4.
pkg_check_modules(PC_AYATANA_APPINDICATOR_GLIB QUIET ayatana-appindicator-glib)

find_path(AYATANA_APPINDICATOR_GLIB_INCLUDE_DIR NAMES libayatana-appindicator-glib/ayatana-appindicator.h
    HINTS ${PC_AYATANA_APPINDICATOR_GLIB_INCLUDEDIR} ${PC_AYATANA_APPINDICATOR_GLIB_INCLUDE_DIRS}
    )

find_library(AYATANA_APPINDICATOR_GLIB_LIBRARY NAMES ayatana-appindicator-glib
    HINTS ${PC_AYATANA_APPINDICATOR_GLIB_LIBDIR} ${PC_AYATANA_APPINDICATOR_GLIB_LIBRARY_DIRS}
    )


    if(AYATANA_APPINDICATOR_GLIB_INCLUDE_DIR AND AYATANA_APPINDICATOR_GLIB_LIBRARY)
    set(APPINDICATOR_FOUND TRUE)
    add_definitions(-DHAVE_AYATANA_LIBAPPINDICATOR_GLIB)
    set(APPINDICATOR_LIBRARIES ${AYATANA_APPINDICATOR_GLIB_LIBRARY})
    set(APPINDICATOR_INCLUDE_DIRS ${AYATANA_APPINDICATOR_GLIB_INCLUDE_DIR})
else()
    set(APPINDICATOR_FOUND FALSE)
endif()

mark_as_advanced(AYATANA_APPINDICATOR_GLIB_INCLUDE_DIR AYATANA_APPINDICATOR_GLIB_LIBRARY)
