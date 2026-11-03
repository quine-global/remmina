/*
 * Remmina - The GTK+ Remote Desktop Client
 * Copyright (C) 2010-2011 Vic Lee
 * Copyright (C) 2014-2015 Antenore Gatta, Fabio Castelli, Giovanni Panozzo
 * Copyright (C) 2016-2023 Antenore Gatta, Giovanni Panozzo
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

#include "rdp_settings.h"
#include <freerdp/locale/keyboard.h>
#include <gdk/gdk.h>
#if defined(GDK_WINDOWING_WAYLAND)
#include <gdk/wayland/gdkwayland.h>
#endif

static guint keyboard_layout = 0;
static guint rdp_keyboard_layout = 0;
static gchar *rdp_keyboard_remapping_list = NULL;

static void remmina_rdp_settings_kbd_init(void)
{
	TRACE_CALL(__func__);
#if defined(GDK_WINDOWING_WAYLAND)
	GdkDisplay* disp = gdk_display_get_default();
	if (GDK_IS_WAYLAND_DISPLAY(disp)) {
		keyboard_layout = 0;
		return;
	}
#endif

#if FREERDP_CHECK_VERSION(3, 0, 0)
#if !defined(WITHOUT_FREERDP_3x_DEPRECATED)
	keyboard_layout = freerdp_keyboard_init(rdp_keyboard_layout);
#else
#warning "TODO: freerdp_keyboard_init not implemented!"
#endif
#else
	g_free(rdp_keyboard_remapping_list);
	rdp_keyboard_remapping_list = remmina_plugin_service->pref_get_value("rdp_kbd_remap");
	REMMINA_PLUGIN_DEBUG("rdp_keyboard_remapping_list: %s", rdp_keyboard_remapping_list);
	keyboard_layout = freerdp_keyboard_init_ex(rdp_keyboard_layout, rdp_keyboard_remapping_list);
#endif
}

void remmina_rdp_settings_init(void)
{
	TRACE_CALL(__func__);
	gchar *value;

	value = remmina_plugin_service->pref_get_value("rdp_keyboard_layout");

	if (value && value[0])
		rdp_keyboard_layout = strtoul(value, NULL, 16);

	g_free(value);

#if !defined(GDK_WINDOWING_WAYLAND)
	remmina_rdp_settings_kbd_init();
#endif
}

guint remmina_rdp_settings_get_keyboard_layout(void)
{
	TRACE_CALL(__func__);
#if defined(GDK_WINDOWING_WAYLAND)
	if (keyboard_layout == 0)
		remmina_rdp_settings_kbd_init();
#endif
	return keyboard_layout;
}

#define REMMINA_TYPE_PLUGIN_RDPSET_GRID         (remmina_rdp_settings_grid_get_type())
#define REMMINA_RDPSET_GRID(obj)                        (G_TYPE_CHECK_INSTANCE_CAST((obj), REMMINA_TYPE_PLUGIN_RDPSET_GRID, RemminaPluginRdpsetGrid))
#define REMMINA_RDPSET_GRID_CLASS(klass)                (G_TYPE_CHECK_CLASS_CAST((klass), REMMINA_TYPE_PLUGIN_RDPSET_GRID, RemminaPluginRdpsetGridClass))
#define REMMINA_IS_PLUGIN_RDPSET_GRID(obj)              (G_TYPE_CHECK_INSTANCE_TYPE((obj), REMMINA_TYPE_PLUGIN_RDPSET_GRID))
#define REMMINA_IS_PLUGIN_RDPSET_GRID_CLASS(klass)      (G_TYPE_CHECK_CLASS_TYPE((klass), REMMINA_TYPE_PLUGIN_RDPSET_GRID))
#define REMMINA_RDPSET_GRID_GET_CLASS(obj)              (G_TYPE_INSTANCE_GET_CLASS((obj), REMMINA_TYPE_PLUGIN_RDPSET_GRID, RemminaPluginRdpsetGridClass))


typedef struct _RemminaPluginRdpsetGridClass {
	GtkGridClass parent_class;
} RemminaPluginRdpsetGridClass;

GType remmina_rdp_settings_grid_get_type(void) G_GNUC_CONST;

G_DEFINE_TYPE(RemminaPluginRdpsetGrid, remmina_rdp_settings_grid, GTK_TYPE_GRID)

static void remmina_rdp_settings_grid_class_init(RemminaPluginRdpsetGridClass *klass)
{
	TRACE_CALL(__func__);
}

static void remmina_rdp_settings_store_append_string(GListStore *store, const gchar *str)
{
	GtkStringObject *sobj = gtk_string_object_new(str);
	g_list_store_append(store, sobj);
	g_object_unref(sobj);
}

guint remmina_rdp_get_guint_from_keyboard_layout(const gchar* keyboard_layout_str)
{
	guint keyboard_layout_int;

	if (sscanf(keyboard_layout_str, "%08X", &keyboard_layout_int) != 1) {
		return 0;
	}
	return keyboard_layout_int;
}

static void remmina_rdp_settings_grid_destroy(GtkWidget *widget, gpointer data)
{
	TRACE_CALL(__func__);
	gchar *s;
	guint new_layout;
	RemminaPluginRdpsetGrid *grid;
	gint val;
	const gchar* dropdown_string;
	GObject *selected_item;
	guint device_scale_factor_selected_index;
	guint desktop_orientation_selected_index;

	grid = REMMINA_RDPSET_GRID(widget);

	selected_item = gtk_drop_down_get_selected_item(GTK_DROP_DOWN(grid->keyboard_layout_dropdown));
	if (selected_item && G_TYPE_CHECK_INSTANCE_TYPE(selected_item, GTK_TYPE_STRING_OBJECT)) {
		dropdown_string = gtk_string_object_get_string(GTK_STRING_OBJECT(selected_item));
		new_layout = remmina_rdp_get_guint_from_keyboard_layout(dropdown_string);
		if (new_layout != rdp_keyboard_layout) {
			rdp_keyboard_layout = new_layout;
			s = g_strdup_printf("%X", new_layout);
			remmina_plugin_service->pref_set_value("rdp_keyboard_layout", s);
			g_free(s);

			remmina_rdp_settings_kbd_init();
		}
	}
	g_object_unref(grid->keyboard_layout_dropdown);
	g_object_unref(grid->keyboard_layout_store);
	g_object_unref(grid->quality_store);

	remmina_plugin_service->pref_set_value("rdp_use_client_keymap",
					       gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->use_client_keymap_check)) ? "1" : "0");
	g_object_unref(grid->use_client_keymap_check);

	remmina_plugin_service->pref_set_value("rdp_disable_smooth_scrolling",
					       gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->disable_smooth_scrolling_check)) ? "1" : "0");
	g_object_unref(grid->disable_smooth_scrolling_check);

	remmina_plugin_service->pref_set_value("rdp_reconnect_attempts",
					         gtk_entry_buffer_get_text(gtk_entry_get_buffer(GTK_ENTRY(grid->reconnect_attempts))));
	g_object_unref(grid->reconnect_attempts);

	remmina_plugin_service->pref_set_value("rdp_auth_filter",
					       gtk_entry_buffer_get_text(gtk_entry_get_buffer(GTK_ENTRY(grid->auth_filter))));
	g_object_unref(grid->auth_filter);

	remmina_plugin_service->pref_set_value("rdp_kbd_remap",
					       gtk_entry_buffer_get_text(gtk_entry_get_buffer(GTK_ENTRY(grid->kbd_remap))));
	g_object_unref(grid->kbd_remap);

	s = g_strdup_printf("%X", grid->quality_values[0]);
	remmina_plugin_service->pref_set_value("rdp_quality_0", s);
	g_free(s);

	s = g_strdup_printf("%X", grid->quality_values[1]);
	remmina_plugin_service->pref_set_value("rdp_quality_1", s);
	g_free(s);

	s = g_strdup_printf("%X", grid->quality_values[2]);
	remmina_plugin_service->pref_set_value("rdp_quality_2", s);
	g_free(s);

	s = g_strdup_printf("%X", grid->quality_values[9]);
	remmina_plugin_service->pref_set_value("rdp_quality_9", s);
	g_free(s);

	device_scale_factor_selected_index = gtk_drop_down_get_selected(GTK_DROP_DOWN(grid->device_scale_factor_dropdown));
	val = remmina_rdp_settings_get_device_scale_factor_int_from_dropdown_index(device_scale_factor_selected_index);

	s = g_strdup_printf("%d", val);
	remmina_plugin_service->pref_set_value("rdp_deviceScaleFactor", s);
	g_free(s);
	g_object_unref(grid->device_scale_factor_dropdown);
	g_object_unref(grid->device_scale_factor_store);
	

	val = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(grid->desktop_scale_factor_spin));
	s = g_strdup_printf("%d", val);
	remmina_plugin_service->pref_set_value("rdp_desktopScaleFactor", s);
	g_free(s);
	g_object_unref(grid->desktop_scale_factor_spin);

	desktop_orientation_selected_index = gtk_drop_down_get_selected(GTK_DROP_DOWN(grid->desktop_orientation_dropdown));
	val = remmina_rdp_settings_get_desktop_orientation_int_from_dropdown_index(desktop_orientation_selected_index);

	s = g_strdup_printf("%d", val);
	g_object_unref(grid->desktop_orientation_dropdown);
	g_object_unref(grid->desktop_orientation_store);

	remmina_plugin_service->pref_set_value("rdp_desktopOrientation", s);
	g_free(s);
}

static void remmina_rdp_settings_grid_load_layout(RemminaPluginRdpsetGrid *grid)
{
	TRACE_CALL(__func__);
	gchar *s;
	RDP_KEYBOARD_LAYOUT *layouts;

	remmina_rdp_settings_store_append_string(grid->keyboard_layout_store, _("<Auto-detect>"));

	if (rdp_keyboard_layout == 0) {
		gtk_drop_down_set_selected(GTK_DROP_DOWN(grid->keyboard_layout_dropdown), 0);
	}

	gtk_label_set_text(GTK_LABEL(grid->keyboard_layout_label), "-");

#if FREERDP_VERSION_MAJOR >= 3
	size_t layout_count = 0;
	layouts = freerdp_keyboard_get_layouts(RDP_KEYBOARD_LAYOUT_TYPE_STANDARD | RDP_KEYBOARD_LAYOUT_TYPE_VARIANT, &layout_count);

	for (DWORD i = 0; i < layout_count; i++) {
		s = g_strdup_printf("%08X - %s", layouts[i].code, layouts[i].name);
		remmina_rdp_settings_store_append_string(grid->keyboard_layout_store, s);

		if (rdp_keyboard_layout == layouts[i].code) {
			gtk_drop_down_set_selected(GTK_DROP_DOWN(grid->keyboard_layout_dropdown), i + 1);
		}

		if (keyboard_layout == layouts[i].code)
			gtk_label_set_text(GTK_LABEL(grid->keyboard_layout_label), s);

		g_free(s);
	}

	freerdp_keyboard_layouts_free(layouts, layout_count);
#else
	layouts = freerdp_keyboard_get_layouts(RDP_KEYBOARD_LAYOUT_TYPE_STANDARD | RDP_KEYBOARD_LAYOUT_TYPE_VARIANT);

	for (DWORD i = 0; layouts[i].code; i++) {
		s = g_strdup_printf("%08X - %s", layouts[i].code, layouts[i].name);
		remmina_rdp_settings_store_append_string(grid->keyboard_layout_store, s);

		if (rdp_keyboard_layout == layouts[i].code) {
			gtk_drop_down_set_selected(GTK_DROP_DOWN(grid->keyboard_layout_dropdown), i + 1);
		}

		if (keyboard_layout == layouts[i].code)
			gtk_label_set_text(GTK_LABEL(grid->keyboard_layout_label), s);

		g_free(s);
	}

	freerdp_keyboard_layouts_free(layouts);
#endif
}

static void remmina_rdp_settings_grid_load_devicescalefactor_dropdown(RemminaPluginRdpsetGrid *grid)
{
	TRACE_CALL(__func__);

	remmina_rdp_settings_store_append_string(grid->device_scale_factor_store, "<Not set>");
	remmina_rdp_settings_store_append_string(grid->device_scale_factor_store, "100%");
	remmina_rdp_settings_store_append_string(grid->device_scale_factor_store, "140%");
	remmina_rdp_settings_store_append_string(grid->device_scale_factor_store, "180%");
}

static void remmina_rdp_settings_grid_load_desktoporientation_dropdown(RemminaPluginRdpsetGrid *grid)
{
	TRACE_CALL(__func__);

	remmina_rdp_settings_store_append_string(grid->desktop_orientation_store, "0°");
	remmina_rdp_settings_store_append_string(grid->desktop_orientation_store, "90°");
	remmina_rdp_settings_store_append_string(grid->desktop_orientation_store, "180°");
	remmina_rdp_settings_store_append_string(grid->desktop_orientation_store, "270°");
}

static void remmina_rdp_settings_grid_load_quality(RemminaPluginRdpsetGrid *grid)
{
	TRACE_CALL(__func__);
	gchar *value;

	remmina_rdp_settings_store_append_string(grid->quality_store, _("<Choose a quality level to edit…>"));
	remmina_rdp_settings_store_append_string(grid->quality_store, _("Poor (fastest)"));
	remmina_rdp_settings_store_append_string(grid->quality_store, _("Medium"));
	remmina_rdp_settings_store_append_string(grid->quality_store, _("Good"));
	remmina_rdp_settings_store_append_string(grid->quality_store, _("Best (slowest)"));

	memset(grid->quality_values, 0, sizeof(grid->quality_values));

	value = remmina_plugin_service->pref_get_value("rdp_quality_0");
	grid->quality_values[0] = (value && value[0] ? strtoul(value, NULL, 16) : DEFAULT_QUALITY_0);
	g_free(value);

	value = remmina_plugin_service->pref_get_value("rdp_quality_1");
	grid->quality_values[1] = (value && value[0] ? strtoul(value, NULL, 16) : DEFAULT_QUALITY_1);
	g_free(value);

	value = remmina_plugin_service->pref_get_value("rdp_quality_2");
	grid->quality_values[2] = (value && value[0] ? strtoul(value, NULL, 16) : DEFAULT_QUALITY_2);
	g_free(value);

	value = remmina_plugin_service->pref_get_value("rdp_quality_9");
	grid->quality_values[9] = (value && value[0] ? strtoul(value, NULL, 16) : DEFAULT_QUALITY_9);
	g_free(value);
}

void remmina_rdp_settings_appscale_on_selected(GtkDropDown* dropdown, RemminaPluginRdpsetGrid *grid)
{
	// This function is needed with remmina_rdp_settings_appscale_on_changed as it is called
	// after setting the callback function
	TRACE_CALL(__func__);
	guint dropdown_selected_index;

	dropdown_selected_index = gtk_drop_down_get_selected(dropdown);
	if (dropdown_selected_index == 0) {
		gtk_widget_set_sensitive(GTK_WIDGET(grid->desktop_scale_factor_spin), FALSE);
		gtk_spin_button_set_range(GTK_SPIN_BUTTON(grid->desktop_scale_factor_spin), 0, 0);
		gtk_spin_button_set_value(GTK_SPIN_BUTTON(grid->desktop_scale_factor_spin), 0);
	} else {
		gtk_widget_set_sensitive(GTK_WIDGET(grid->desktop_scale_factor_spin), TRUE);
		gtk_spin_button_set_range(GTK_SPIN_BUTTON(grid->desktop_scale_factor_spin), 100, 500);
	}
}

static void remmina_rdp_settings_appscale_on_changed(GObject* self, GParamSpec* pspec, gpointer user_data)
{
	TRACE_CALL(__func__);
	GtkDropDown* appscale_dropdown = GTK_DROP_DOWN(self);
	RemminaPluginRdpsetGrid *grid = user_data;

	remmina_rdp_settings_appscale_on_selected(appscale_dropdown, grid);
}

guint remmina_rdp_settings_get_dropdown_index_from_device_scale_factor_int(int deviceScaleFactor)
{
	TRACE_CALL(__func__);

	// Map device_scale_factor integers to dropdown menu index
	if (deviceScaleFactor == 0) {
		return 0;
	}
	else if (deviceScaleFactor == 100) {
		return 1;
	}
	else if (deviceScaleFactor == 140) {
		return 2;
	}
	else if (deviceScaleFactor == 180) {
		return 3;
	}
	return 0;
}

guint remmina_rdp_settings_get_dropdown_index_from_desktop_orientation_int(int desktopOrientation)
{
	TRACE_CALL(__func__);

	// Map desktop_orientation integers to dropdown menu index
	if (desktopOrientation == 0) {
		return 0;
	}
	else if (desktopOrientation == 90) {
		return 1;
	}
	else if (desktopOrientation == 180) {
		return 2;
	}
	else if (desktopOrientation == 270) {
		return 3;
	}
	return 0;
}

gint remmina_rdp_settings_get_device_scale_factor_int_from_dropdown_index(guint selected_int)
{
	TRACE_CALL(__func__);

	// Map dropdown menu index to device_scale_factor integers
	if (selected_int == 0) {
		return 0;
	}
	else if (selected_int == 1) {
		return 100;
	}
	else if (selected_int == 2) {
		return 140;
	}
	else if (selected_int == 3) {
		return 180;
	}
	return 0;
}

gint remmina_rdp_settings_get_desktop_orientation_int_from_dropdown_index(guint selected_int)
{
	TRACE_CALL(__func__);

	// Map dropdown menu index to desktop_orientation integers
	if (selected_int == 0) {
		return 0;
	}
	else if (selected_int == 1) {
		return 90;
	}
	else if (selected_int == 2) {
		return 180;
	}
	else if (selected_int == 3) {
		return 270;
	}
	return 0;
}

gint remmina_rdp_settings_get_quality_store_int_from_dropdown_index(guint selected_int)
{
	TRACE_CALL(__func__);

	// Before these ints were hard coded in gtk_tree_model
	// Map quality_store integers to dropdown menu index
	if (selected_int == 0) {
		return -1;
	}
	else if (selected_int == 1) {
		return 0;
	}
	else if (selected_int == 2) {
		return 1;
	}
	else if (selected_int == 3) {
		return 2;
	}
	else if (selected_int == 4) {
		return 9;
	}
	return -1;
}

static void remmina_rdp_settings_quality_on_changed(GObject* self, GParamSpec* pspec, gpointer user_data)
{
	TRACE_CALL(__func__);
	guint v;
	gint i = 0;
	gboolean sensitive;
	guint selected_int;

	GtkDropDown* quality_dropdown = GTK_DROP_DOWN(self);
	RemminaPluginRdpsetGrid *grid = user_data;

	selected_int = gtk_drop_down_get_selected(quality_dropdown);
	sensitive = (selected_int != 0);
	i = remmina_rdp_settings_get_quality_store_int_from_dropdown_index(selected_int);

	if (sensitive) {
		v = grid->quality_values[i];
	}
	else {
		v = 0x3f;       /* All checkboxes disabled */
	}

	gtk_check_button_set_active(GTK_CHECK_BUTTON(grid->wallpaper_check), (v & 1) == 0);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(grid->windowdrag_check), (v & 2) == 0);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(grid->menuanimation_check), (v & 4) == 0);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(grid->theme_check), (v & 8) == 0);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(grid->cursorshadow_check), (v & 0x20) == 0);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(grid->cursorblinking_check), (v & 0x40) == 0);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(grid->fontsmoothing_check), (v & 0x80) != 0);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(grid->composition_check), (v & 0x100) != 0);


	gtk_widget_set_sensitive(GTK_WIDGET(grid->wallpaper_check), sensitive);
	gtk_widget_set_sensitive(GTK_WIDGET(grid->windowdrag_check), sensitive);
	gtk_widget_set_sensitive(GTK_WIDGET(grid->menuanimation_check), sensitive);
	gtk_widget_set_sensitive(GTK_WIDGET(grid->theme_check), sensitive);
	gtk_widget_set_sensitive(GTK_WIDGET(grid->cursorshadow_check), sensitive);
	gtk_widget_set_sensitive(GTK_WIDGET(grid->cursorblinking_check), sensitive);
	gtk_widget_set_sensitive(GTK_WIDGET(grid->fontsmoothing_check), sensitive);
	gtk_widget_set_sensitive(GTK_WIDGET(grid->composition_check), sensitive);
}

static void remmina_rdp_settings_quality_option_on_toggled(GtkCheckButton *checkbutton, RemminaPluginRdpsetGrid *grid)
{
	TRACE_CALL(__func__);
	guint v;
	guint i = 0;
	guint selected_int;

	selected_int = gtk_drop_down_get_selected(GTK_DROP_DOWN(grid->quality_dropdown));

	if (selected_int != 0) {
		i = remmina_rdp_settings_get_quality_store_int_from_dropdown_index(selected_int);
		v = 0;
		v |= (gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->wallpaper_check)) ? 0 : 1);
		v |= (gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->windowdrag_check)) ? 0 : 2);
		v |= (gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->menuanimation_check)) ? 0 : 4);
		v |= (gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->theme_check)) ? 0 : 8);
		v |= (gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->cursorshadow_check)) ? 0 : 0x20);
		v |= (gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->cursorblinking_check)) ? 0 : 0x40);
		v |= (gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->fontsmoothing_check)) ? 0x80 : 0);
		v |= (gtk_check_button_get_active(GTK_CHECK_BUTTON(grid->composition_check)) ? 0x100 : 0);
		grid->quality_values[i] = v;
	}
}

static void remmina_rdp_settings_grid_init(RemminaPluginRdpsetGrid *grid)
{
	TRACE_CALL(__func__);
	gchar *s;
	GtkWidget *widget;
	int desktopOrientation, desktopScaleFactor, deviceScaleFactor;

	/* Create the grid */
	g_signal_connect(G_OBJECT(grid), "destroy", G_CALLBACK(remmina_rdp_settings_grid_destroy), NULL);
	gtk_grid_set_row_homogeneous(GTK_GRID(grid), FALSE);
	gtk_grid_set_column_homogeneous(GTK_GRID(grid), FALSE);
	//gtk_container_set_border_width(GTK_CONTAINER(grid), 8);
	gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 4);

	/* Create the content */
	widget = gtk_label_new(_("Keyboard layout"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_end(GTK_WIDGET(widget), 6);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 18);
	gtk_widget_set_margin_top(GTK_WIDGET(widget), 18);
	gtk_grid_attach(GTK_GRID(grid), widget, 0, 0, 1, 1);

	grid->keyboard_layout_store = g_list_store_new(GTK_TYPE_STRING_OBJECT);
	widget = gtk_drop_down_new(G_LIST_MODEL(grid->keyboard_layout_store), NULL);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 0, 2, 1);

	grid->keyboard_layout_dropdown = widget;
	g_object_ref(widget);

	widget = gtk_label_new("-");
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 1, 2, 1);
	grid->keyboard_layout_label = widget;

	remmina_rdp_settings_grid_load_layout(grid);

	widget = gtk_check_button_new_with_label(_("Use client keyboard mapping"));
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 2, 1, 1);
	grid->use_client_keymap_check = widget;
	g_object_ref(widget);

	s = remmina_plugin_service->pref_get_value("rdp_use_client_keymap");
	gtk_check_button_set_active((GtkCheckButton*)widget,
				     s && s[0] == '1' ? TRUE : FALSE);
	g_free(s);

	widget = gtk_label_new(_("Keyboard scancode remapping"));
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 3, 1, 1);
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	widget = gtk_entry_new();
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_END);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_grid_attach(GTK_GRID(grid), widget, 2, 3, 1, 1);
	//gtk_entry_set_width_chars(GTK_ENTRY(widget), 32);
#if FREERDP_CHECK_VERSION(2, 3, 0)
	/* This is the default, but we set it to make things crystal clear */
	gtk_widget_set_sensitive (widget, TRUE);
	gtk_widget_set_tooltip_text(widget, _("List of key=value,… pairs to remap scancodes. E.g. 0x56=0x29,0x29=0x56"));
#else
	gtk_widget_set_sensitive (widget, FALSE);
	gtk_widget_set_tooltip_text(widget, _("FreeRDP > 2.3.0 is required to map scancodes"));
#endif
	s = remmina_plugin_service->pref_get_value("rdp_kbd_remap");
	if (s && s[0])
		gtk_editable_set_text(GTK_EDITABLE(widget), s);
	g_free(s);
	grid->kbd_remap = widget;
	g_object_ref(widget);

	widget = gtk_label_new(_("Quality settings"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_end(GTK_WIDGET(widget), 6);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 18);
	gtk_grid_attach(GTK_GRID(grid), widget, 0, 4, 1, 1);

	grid->quality_store = g_list_store_new(GTK_TYPE_STRING_OBJECT);
	widget = gtk_drop_down_new(G_LIST_MODEL(grid->quality_store), NULL);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 4, 2, 1);

	g_signal_connect(G_OBJECT(widget), "notify::selected",
			 G_CALLBACK(remmina_rdp_settings_quality_on_changed), grid);
	grid->quality_dropdown = widget;

	widget = gtk_check_button_new_with_label(_("Wallpaper"));
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 5, 1, 1);
	g_signal_connect(G_OBJECT(widget), "toggled",
			 G_CALLBACK(remmina_rdp_settings_quality_option_on_toggled), grid);
	grid->wallpaper_check = widget;

	widget = gtk_check_button_new_with_label(_("Window drag"));
	gtk_grid_attach(GTK_GRID(grid), widget, 2, 5, 1, 1);
	g_signal_connect(G_OBJECT(widget), "toggled",
			 G_CALLBACK(remmina_rdp_settings_quality_option_on_toggled), grid);
	grid->windowdrag_check = widget;

	widget = gtk_check_button_new_with_label(_("Menu animation"));
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 6, 1, 1);
	g_signal_connect(G_OBJECT(widget), "toggled",
			 G_CALLBACK(remmina_rdp_settings_quality_option_on_toggled), grid);
	grid->menuanimation_check = widget;

	widget = gtk_check_button_new_with_label(_("Theme"));
	gtk_grid_attach(GTK_GRID(grid), widget, 2, 6, 1, 1);
	g_signal_connect(G_OBJECT(widget), "toggled",
			 G_CALLBACK(remmina_rdp_settings_quality_option_on_toggled), grid);
	grid->theme_check = widget;

	widget = gtk_check_button_new_with_label(_("Cursor shadow"));
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 7, 1, 1);
	g_signal_connect(G_OBJECT(widget), "toggled",
			 G_CALLBACK(remmina_rdp_settings_quality_option_on_toggled), grid);
	grid->cursorshadow_check = widget;

	widget = gtk_check_button_new_with_label(_("Cursor blinking"));
	gtk_grid_attach(GTK_GRID(grid), widget, 2, 7, 1, 1);
	g_signal_connect(G_OBJECT(widget), "toggled",
			 G_CALLBACK(remmina_rdp_settings_quality_option_on_toggled), grid);
	grid->cursorblinking_check = widget;

	widget = gtk_check_button_new_with_label(_("Font smoothing"));
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 8, 1, 1);
	g_signal_connect(G_OBJECT(widget), "toggled",
			 G_CALLBACK(remmina_rdp_settings_quality_option_on_toggled), grid);
	grid->fontsmoothing_check = widget;

	widget = gtk_check_button_new_with_label(_("Composition"));
	gtk_grid_attach(GTK_GRID(grid), widget, 2, 8, 1, 1);
	g_signal_connect(G_OBJECT(widget), "toggled",
			 G_CALLBACK(remmina_rdp_settings_quality_option_on_toggled), grid);
	grid->composition_check = widget;

	remmina_rdp_settings_grid_load_quality(grid);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(grid->quality_dropdown), 0);


	widget = gtk_label_new(_("Remote scale factor"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_end(GTK_WIDGET(widget), 6);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 18);
	gtk_grid_attach(GTK_GRID(grid), widget, 0, 9, 1, 1);

	grid->device_scale_factor_store = g_list_store_new(GTK_TYPE_STRING_OBJECT);
	grid->desktop_orientation_store = g_list_store_new(GTK_TYPE_STRING_OBJECT);

	remmina_rdp_settings_get_orientation_scale_prefs(&desktopOrientation, &desktopScaleFactor, &deviceScaleFactor);
	remmina_rdp_settings_grid_load_devicescalefactor_dropdown(grid);
	remmina_rdp_settings_grid_load_desktoporientation_dropdown(grid);

	widget = gtk_label_new(_("Desktop scale factor %"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 9, 1, 1);

	widget = gtk_spin_button_new_with_range(0, 10000, 1);
	gtk_grid_attach(GTK_GRID(grid), widget, 2, 9, 1, 1);
	grid->desktop_scale_factor_spin = widget;

	widget = gtk_label_new(_("Device scale factor %"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 10, 1, 1);

	widget = gtk_drop_down_new(G_LIST_MODEL(grid->device_scale_factor_store), NULL);
	gtk_grid_attach(GTK_GRID(grid), widget, 2, 10, 1, 1);

	grid->device_scale_factor_dropdown = widget;
	g_object_ref(widget);

	gtk_drop_down_set_selected(GTK_DROP_DOWN(grid->device_scale_factor_dropdown),
							remmina_rdp_settings_get_dropdown_index_from_device_scale_factor_int(deviceScaleFactor));
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(grid->desktop_scale_factor_spin), (gdouble)desktopScaleFactor);
	g_object_ref(grid->desktop_scale_factor_spin);

	g_signal_connect(G_OBJECT(widget), "notify::selected",
			 G_CALLBACK(remmina_rdp_settings_appscale_on_changed), grid);
	remmina_rdp_settings_appscale_on_selected(GTK_DROP_DOWN(grid->device_scale_factor_dropdown), grid);

	widget = gtk_label_new(_("Desktop orientation"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_end(GTK_WIDGET(widget), 6);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 18);
	gtk_grid_attach(GTK_GRID(grid), widget, 0, 11, 1, 1);

	widget = gtk_drop_down_new(G_LIST_MODEL(grid->desktop_orientation_store), NULL);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 11, 2, 1);

	grid->desktop_orientation_dropdown = widget;
	g_object_ref(widget);

	gtk_drop_down_set_selected(GTK_DROP_DOWN(grid->desktop_orientation_dropdown),
							remmina_rdp_settings_get_dropdown_index_from_desktop_orientation_int(desktopOrientation));

	widget = gtk_label_new(_("Input device settings"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_end(GTK_WIDGET(widget), 6);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 18);
	gtk_grid_attach(GTK_GRID(grid), widget, 0, 12, 1, 1);

	widget = gtk_check_button_new_with_label(_("Disable smooth scrolling"));
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 12, 2, 1);
	grid->disable_smooth_scrolling_check = widget;
	g_object_ref(grid->disable_smooth_scrolling_check);

	s = remmina_plugin_service->pref_get_value("rdp_disable_smooth_scrolling");
	gtk_check_button_set_active(GTK_CHECK_BUTTON(widget),
				     s && s[0] == '1' ? TRUE : FALSE);
	g_free(s);

	widget = gtk_label_new(_("General settings"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_end(GTK_WIDGET(widget), 6);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 18);
	gtk_grid_attach(GTK_GRID(grid), widget, 0, 13, 1, 1);
	widget = gtk_label_new(_("Reconnect attempts number"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 13, 1, 1);
	widget = gtk_entry_new();
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_END);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_grid_attach(GTK_GRID(grid), widget, 2, 13, 1, 1);
	gtk_entry_set_input_purpose(GTK_ENTRY(widget), GTK_INPUT_PURPOSE_NUMBER);
	gtk_entry_set_input_hints(GTK_ENTRY(widget), GTK_INPUT_HINT_NONE);
	gtk_widget_set_tooltip_text(widget, _("The maximum number of reconnect attempts upon an RDP disconnect (default: 20)"));
	s = remmina_plugin_service->pref_get_value("rdp_reconnect_attempts");
	if (s && s[0])
		gtk_editable_set_text(GTK_EDITABLE(widget), s);
	g_free(s);
	grid->reconnect_attempts = widget;
	g_object_ref(grid->reconnect_attempts);


	widget = gtk_label_new(_("Auth settings"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_end(GTK_WIDGET(widget), 6);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 18);
	gtk_grid_attach(GTK_GRID(grid), widget, 0, 14, 1, 1);
	widget = gtk_label_new(_("FreeRDP auth-pkg-list"));
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_widget_set_margin_start(GTK_WIDGET(widget), 6);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, 14, 1, 1);
	widget = gtk_entry_new();
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_END);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	gtk_grid_attach(GTK_GRID(grid), widget, 2, 14, 1, 1);
	gtk_entry_set_input_purpose(GTK_ENTRY(widget), GTK_INPUT_PURPOSE_NUMBER);
	gtk_entry_set_input_hints(GTK_ENTRY(widget), GTK_INPUT_HINT_NONE);
	gtk_widget_set_tooltip_text(widget, _("Authentication package filter(comma-separated list, use '!' to exclude)"));
	s = remmina_plugin_service->pref_get_value("rdp_auth_filter");
	if (s && s[0]) {
		gtk_editable_set_text(GTK_EDITABLE(widget), s);
	}
	g_free(s);
	grid->auth_filter = widget;
	g_object_ref(grid->auth_filter);

}

GtkWidget *remmina_rdp_settings_new(RemminaPrefPlugin* plugin)
{
	TRACE_CALL(__func__);
	GtkWidget *widget;

	widget = GTK_WIDGET(g_object_new(REMMINA_TYPE_PLUGIN_RDPSET_GRID, NULL));
	gtk_widget_set_visible(widget, TRUE);

	return widget;
}

void remmina_rdp_settings_get_orientation_scale_prefs(int *desktopOrientation, int *desktopScaleFactor, int *deviceScaleFactor)
{
	TRACE_CALL(__func__);

	/* See https://msdn.microsoft.com/en-us/library/cc240510.aspx */

	int orientation, dpsf, desf;
	gchar *s;

	*desktopOrientation = *desktopScaleFactor = *deviceScaleFactor = 0;

	s = remmina_plugin_service->pref_get_value("rdp_desktopOrientation");
	orientation = s ? atoi(s) : 0;
	g_free(s);
	if (orientation != 90 && orientation != 180 && orientation != 270)
		orientation = 0;
	*desktopOrientation = orientation;

	s = remmina_plugin_service->pref_get_value("rdp_desktopScaleFactor");
	dpsf = s ? atoi(s) : 0;
	g_free(s);
	if (dpsf < 100 || dpsf > 500)
		return;

	s = remmina_plugin_service->pref_get_value("rdp_deviceScaleFactor");
	desf = s ? atoi(s) : 0;
	g_free(s);
	if (desf != 100 && desf != 140 && desf != 180)
		return;

	*desktopScaleFactor = dpsf;
	*deviceScaleFactor = desf;
}
