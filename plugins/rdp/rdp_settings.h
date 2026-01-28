/*
 * Remmina - The GTK+ Remote Desktop Client
 * Copyright (C) 2010-2011 Vic Lee
 * Copyright (C) 2017-2023 Antenore Gatta, Giovanni Panozzo
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA  02110-1301, USA.
 *
 *  In addition, as a special exception, the copyright holders give
 *  permission to link the code of portions of this program with the
 *  OpenSSL library under certain conditions as described in each
 *  individual source file, and distribute linked combinations
 *  including the two.
 *  You must obey the GNU General Public License in all respects
 *  for all of the code used other than OpenSSL. *  If you modify
 *  file(s) with this exception, you may extend this exception to your
 *  version of the file(s), but you are not obligated to do so. *  If you
 *  do not wish to do so, delete this exception statement from your
 *  version. *  If you delete this exception statement from all source
 *  files in the program, then also delete it here.
 *
 */

#pragma once

#include <glib.h>
#include "rdp_plugin.h"

G_BEGIN_DECLS

typedef struct _RemminaPluginRdpsetGrid {
	GtkGrid		grid;

	GtkWidget *	keyboard_layout_label;
	GtkWidget *	keyboard_layout_dropdown;
	GListStore * keyboard_layout_store;

	GtkWidget *	quality_dropdown;
	GListStore * quality_store;
	GtkWidget *	wallpaper_check;
	GtkWidget *	windowdrag_check;
	GtkWidget *	menuanimation_check;
	GtkWidget *	theme_check;
	GtkWidget *	cursorshadow_check;
	GtkWidget *	cursorblinking_check;
	GtkWidget *	fontsmoothing_check;
	GtkWidget *	composition_check;
	GtkWidget *	use_client_keymap_check;
	GtkWidget *	disable_smooth_scrolling_check;
	GtkWidget *	reconnect_attempts;
	GtkWidget *	kbd_remap;
	GtkWidget *	auth_filter;

	/* FreeRDP /scale-desktop: Scaling of desktop app */
	GtkWidget *	desktop_scale_factor_spin;
	/* FreeRDP /scale-device: Scaling of appstore app */
	GListStore *	device_scale_factor_store;
	GtkWidget *	device_scale_factor_dropdown;
	/* FreeRDP /orientation: Orientation of display */
    GListStore *	desktop_orientation_store;
	GtkWidget *	desktop_orientation_dropdown;

	guint		quality_values[10];
} RemminaPluginRdpsetGrid;

void remmina_rdp_settings_init(void);
guint remmina_rdp_settings_get_keyboard_layout(void);
GtkWidget *remmina_rdp_settings_new(RemminaPrefPlugin* plugin);

void remmina_rdp_settings_get_orientation_scale_prefs(int *desktopOrientation, int *desktopScaleFactor, int *deviceScaleFactor);
void remmina_rdp_settings_appscale_on_selected(GtkDropDown* dropdown, RemminaPluginRdpsetGrid *grid);
guint remmina_rdp_get_guint_from_keyboard_layout(const gchar* keyboard_layout_str);
gint remmina_rdp_settings_get_quality_store_int_from_dropdown_index(guint selected_int);
gint remmina_rdp_settings_get_device_scale_factor_int_from_dropdown_index(guint selected_int);
gint remmina_rdp_settings_get_desktop_orientation_int_from_dropdown_index(guint selected_int);
guint remmina_rdp_settings_get_dropdown_index_from_desktop_orientation_int(int desktopOrientation);
guint remmina_rdp_settings_get_dropdown_index_from_device_scale_factor_int(int deviceScaleFactor);

G_END_DECLS
