/*
 * Remmina - The GTK+ Remote Desktop Client
 * Copyright (C) 2009-2011 Vic Lee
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

#include "config.h"
#include <gtk/gtk.h>
#include <glib/gi18n.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef HAVE_NETDB_H
#include <netdb.h>
#endif
#ifdef HAVE_SYS_SOCKET_H
#include <sys/socket.h>
#endif
#ifdef HAVE_SYS_UN_H
#include <sys/un.h>
#endif
#ifdef GDK_WINDOWING_X11
// #include <gdk/gdkx.h>
// #include <X11/Xlib.h>
// #include <X11/Xutil.h>
// #include <X11/Xatom.h>
#elif defined(GDK_WINDOWING_WAYLAND)
#include <gdk/gdkwayland.h>
#endif
#include "remmina_public.h"
#include "remmina_utils.h"
#include "remmina/remmina_trace_calls.h"


static void remmina_public_dropdown_entry_on_changed(GObject* self, GParamSpec* pspec, gpointer user_data)
{
	// Callback function for the dropdown menu with entry
	GtkEntry *entry;
	guint sel;
	GtkStringList *model;
	const gchar* dropdown_string;
	GtkDropDown *dropdown;

	dropdown = GTK_DROP_DOWN(self);
	entry = GTK_ENTRY(user_data);

	if (!gtk_widget_get_sensitive(GTK_WIDGET(dropdown)))
	{
		return;
	}

	// Get dropdown selected menu option
	// Selecting from the dropdown menu will put that text in the entry
	sel = gtk_drop_down_get_selected(dropdown);
	if (sel == GTK_INVALID_LIST_POSITION) {
		return;
	}

	model = GTK_STRING_LIST(gtk_drop_down_get_model(dropdown));
	dropdown_string = gtk_string_list_get_string(model, sel);
	if (dropdown_string) {
		gtk_editable_set_text(GTK_EDITABLE(entry), dropdown_string);
	}
}


GtkWidget* remmina_public_create_dropdown_entry(const gchar *text, const gchar *def, gboolean descending, gchar *placeholder_text)
{
	// Create a custom widget box with a GtkEntry and GtkDropDown
	// Combo box with entry not supported in gtk4
	TRACE_CALL(__func__);
	GtkWidget *dropdown;
	GtkWidget *entry;
	GtkWidget *dropdown_entry;
	gboolean found;
	gchar *buf, *ptr1, *ptr2;
	gint i;
	GPtrArray *array;
	const char** str_array;
	gint def_location;

	array = g_ptr_array_new_with_free_func(g_free);

	found = FALSE;

	if (text && text[0] != '\0') {
		buf = g_strdup(text);
		ptr1 = buf;
		i = 0;
		while (ptr1 && *ptr1 != '\0') {
			ptr2 = strchr(ptr1, CHAR_DELIMITOR);
			if (ptr2)
				*ptr2++ = '\0';

			if (descending) {
				g_ptr_array_add(array, g_strdup(ptr1));
				if (!found && g_strcmp0(ptr1, def) == 0) {
					found = TRUE;
				}
			} else  {
				g_ptr_array_insert(array, 0, g_strdup(ptr1));
				if (!found && g_strcmp0(ptr1, def) == 0) {
					found = TRUE;
				}
			}

			ptr1 = ptr2;
			i++;
		}

		g_free(buf);
	}

	if (!found && def && def[0] != '\0') {
		g_ptr_array_insert(array, 0, g_strdup(def));
	}

	// Create string array for gtk_drop_down_new_from_strings
	str_array = g_malloc((array->len + 1) * sizeof(const char*));

	// Set unfound def_location as -1
	// def_location is menu location that matches def
	def_location = -1;

	for (guint i = 0; i < array->len; i++) {
		str_array[i] = (const char*) g_ptr_array_index(array, i);
		if (g_strcmp0(str_array[i], def) == 0) {
			def_location = i;
		}
	}
	str_array[array->len] = NULL;

	// Create dropdown menu from str_array
	dropdown = gtk_drop_down_new_from_strings(str_array);
	
	// Set the correct selected menu option
	if (def_location >= 0) {
		gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown), def_location);
	}
	else {
		gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown), GTK_INVALID_LIST_POSITION);
	}

	// Set dropdown insensitive if text is empty
	if (!text || text[0] == '\0') {
		gtk_widget_set_sensitive(dropdown, FALSE);
	}

	// Create box widget with GtkEntry and GtkDropDown
	dropdown_entry = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	
	entry = gtk_entry_new();

	if (placeholder_text != NULL) {
		gtk_entry_set_placeholder_text(GTK_ENTRY(entry), placeholder_text);
		gtk_editable_set_width_chars(GTK_EDITABLE(entry), strlen(placeholder_text));
	}

	gtk_box_append(GTK_BOX(dropdown_entry), entry);
	gtk_box_append(GTK_BOX(dropdown_entry), dropdown);

	g_signal_connect(dropdown, "notify::selected", G_CALLBACK(remmina_public_dropdown_entry_on_changed), entry);

	g_free(str_array);
	g_ptr_array_free(array, TRUE);

	return dropdown_entry;
}

GtkWidget* remmina_public_dropdown_entry_get_entry_widget(GtkWidget *dropdown_entry) {
	// Return entry part of the dropdown_entry widget
	TRACE_CALL(__func__);
	GtkWidget *entry;

	if (!GTK_IS_WIDGET(dropdown_entry)) {
		return NULL;
	}

	// Entry should always be first child of dropdown_entry but check in case no
	entry = gtk_widget_get_first_child(dropdown_entry);

	if (entry == NULL) {
		return NULL;
	}
	else if (!GTK_IS_ENTRY(entry)) {
		entry = gtk_widget_get_last_child(dropdown_entry);
		if (!GTK_IS_ENTRY(entry) || entry == NULL) {
			return NULL;
		}
	}
	return entry;
}

GtkWidget* remmina_public_dropdown_entry_get_dropdown_menu(GtkWidget *dropdown_entry) {
	// Return dropdown menu part of the dropdown_entry widget
	TRACE_CALL(__func__);
	GtkWidget *dropdown;

	if (!GTK_IS_WIDGET(dropdown_entry)) {
		return NULL;
	}

	// Dropdown should always be last child of dropdown_entry but check in case no
	dropdown = gtk_widget_get_last_child(dropdown_entry);

	if (dropdown == NULL) {
		return NULL;
	}
	else if (!GTK_IS_DROP_DOWN(dropdown)) {
		dropdown = gtk_widget_get_first_child(dropdown_entry);
		if (!GTK_IS_DROP_DOWN(dropdown) || dropdown == NULL) {
			return NULL;
		}
	}
	return dropdown;
}


gchar* remmina_public_dropdown_entry_get_active_text(GtkWidget *dropdown_entry)
{
	// Return active text from the entry
	// The dropdown part of the widget can be ignored here
	// since selecting from the dropdown adds the text entry
	TRACE_CALL(__func__);
	GtkWidget *entry;
	GtkEntryBuffer *buf;
	gchar* active_text;

	entry = remmina_public_dropdown_entry_get_entry_widget(dropdown_entry);

	if (entry == NULL) {
		return NULL;
	}

	buf = gtk_entry_get_buffer(GTK_ENTRY(entry));
	active_text = g_strdup(gtk_entry_buffer_get_text(buf));
	return active_text;
}

void remmina_public_dropdown_entry_set_active_text(GtkWidget *dropdown_entry, const gchar* text)
{
	// Set text in entry of dropdown_entry widget
	TRACE_CALL(__func__);
	GtkWidget *entry;
	GtkEntryBuffer *buf;

	entry = remmina_public_dropdown_entry_get_entry_widget(dropdown_entry);

	if (entry == NULL) {
		return;
	}

	buf = gtk_entry_get_buffer(GTK_ENTRY(entry));
	gtk_entry_buffer_set_text(buf, text, strlen(text));
}

gint remmina_public_dropdown_get_index_from_string(GtkDropDown *dropdown, gchar* menu_str)
{
	// Return index of string in dropdown menu for use in gtk_drop_down_set_selected
	GListStore *store;
	guint n_items;
	gchar *str;

	store = G_LIST_STORE(gtk_drop_down_get_model(dropdown));
	n_items = g_list_model_get_n_items(G_LIST_MODEL(store));

	for (guint i = 0; i < n_items; i++) {
		g_autoptr(GObject) item = g_list_model_get_item(G_LIST_MODEL(store), i); 
		if (GTK_IS_STRING_OBJECT(item)) {
			str = (gchar*) gtk_string_object_get_string(GTK_STRING_OBJECT(item));
			if (g_strcmp0(str, menu_str) == 0) {
				return i;
			}
		}
	}

	return -1;
}

GtkWidget*
remmina_public_create_dropdown_text_d(const gchar *text, const gchar *def, const gchar *empty_choice)
{
	TRACE_CALL(__func__);
	GtkWidget *dropdown;
	GListStore *store;

	store = g_list_store_new(GTK_TYPE_STRING_OBJECT);
	dropdown = gtk_drop_down_new(G_LIST_MODEL(store), NULL);

	remmina_public_load_dropdown_text_d(dropdown, text, def, empty_choice);

	return dropdown;
}

void remmina_public_load_dropdown_text_d(GtkWidget *dropdown, const gchar *text, const gchar *def, const gchar *empty_choice)
{
	TRACE_CALL(__func__);
	GListStore *store;
	gint i;
	gchar *buf, *ptr1, *ptr2;
	GtkStringObject *sobj;

	store = G_LIST_STORE(gtk_drop_down_get_model(GTK_DROP_DOWN(dropdown)));
	g_list_store_remove_all(store);

	i = 0;

	if (empty_choice) {
		sobj = gtk_string_object_new(empty_choice);
		g_list_store_append(store, G_OBJECT(sobj));
		g_object_unref(sobj);
		gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown), i);
		i++;
	}

	if (text == NULL || text[0] == '\0')
		return;

	buf = g_strdup(text);
	ptr1 = buf;
	while (ptr1 && *ptr1 != '\0') {
		ptr2 = strchr(ptr1, CHAR_DELIMITOR);
		if (ptr2)
			*ptr2++ = '\0';

		sobj = gtk_string_object_new(ptr1);
		g_list_store_append(store, G_OBJECT(sobj));
		g_object_unref(sobj);

		if (i == 0 || g_strcmp0(ptr1, def) == 0) {
			gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown), i);
		}

		i++;
		ptr1 = ptr2;
	}

	g_free(buf);
}

static void remmina_public_dropdown_setup_row(GtkSignalListItemFactory *factory, GtkListItem *list_item, gpointer user_data) {
    TRACE_CALL(__func__);
	GtkWidget *box;
    GtkWidget *image;
    GtkWidget *label;
	gboolean use_icon;

	use_icon = GPOINTER_TO_INT(user_data);
	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

	if (use_icon) {
		image = gtk_image_new();
		gtk_box_append(GTK_BOX(box), image);
	}

    label = gtk_label_new(NULL);
    gtk_box_append(GTK_BOX(box), label);

    gtk_list_item_set_child(list_item, box);

    if (use_icon) {
		g_object_set_data(G_OBJECT(list_item), "image", image);
	}

    g_object_set_data(G_OBJECT(list_item), "label", label);
}

static void remmina_public_dropdown_bind_row(GtkSignalListItemFactory *factory, GtkListItem *list_item, gpointer user_data) {
    TRACE_CALL(__func__);
	GtkWidget *image;
    GtkWidget *label;
    GtkStringObject *sobj;
	const char *text;
	const char *icon_name;
	gboolean use_icon;

	use_icon = GPOINTER_TO_INT(user_data);
	if (use_icon) {
		image = g_object_get_data(G_OBJECT(list_item), "image");
	}
    label = g_object_get_data(G_OBJECT(list_item), "label");
    sobj = GTK_STRING_OBJECT(gtk_list_item_get_item(list_item));

    text = gtk_string_object_get_string(sobj);
    gtk_label_set_label(GTK_LABEL(label), text);

    if (use_icon) {
		icon_name = g_object_get_data(G_OBJECT(sobj), "icon-name");
		gtk_image_set_from_icon_name(GTK_IMAGE(image), icon_name);
	}
}

GtkWidget* remmina_public_create_dropdown(gboolean use_icon)
{
	// Main function to create GtkDropDown menu
	TRACE_CALL(__func__);
	GtkWidget *dropdown;
	GListStore *store;
	GtkListItemFactory *factory;

	store = g_list_store_new(GTK_TYPE_STRING_OBJECT);

	dropdown = gtk_drop_down_new(G_LIST_MODEL(store), NULL);
	factory = gtk_signal_list_item_factory_new();

	g_signal_connect(factory, "setup", G_CALLBACK(remmina_public_dropdown_setup_row), GINT_TO_POINTER(use_icon));
    g_signal_connect(factory, "bind", G_CALLBACK(remmina_public_dropdown_bind_row), GINT_TO_POINTER(use_icon));

	gtk_drop_down_set_factory(GTK_DROP_DOWN(dropdown), factory);
	gtk_widget_set_hexpand(dropdown, TRUE);

	g_object_unref(factory);
	return dropdown;
}

GtkWidget*
remmina_public_create_dropdown_map(const gpointer *key_value_list, const gchar *def, const gchar *domain)
{
	TRACE_CALL(__func__);
	gint i;
	GtkWidget *dropdown;
	GListStore *store;
	GtkStringObject *sobj;
	gboolean found_match = FALSE;

	dropdown = remmina_public_create_dropdown(FALSE);
	store = G_LIST_STORE(gtk_drop_down_get_model(GTK_DROP_DOWN(dropdown)));

	for (i = 0; key_value_list[i]; i += 2) {
		if (key_value_list[i+1]) {
			sobj = gtk_string_object_new(key_value_list[i+1]);
			// Store the key as object-data so we can retrieve it when saving.
			g_object_set_data_full(G_OBJECT(sobj), "remmina-key",
					       g_strdup(key_value_list[i]), g_free);
			g_list_store_append(store, G_OBJECT(sobj));
			g_object_unref(sobj);
		}

		if (g_strcmp0(key_value_list[i], def) == 0) {
			gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown), i / 2);
			found_match = TRUE;
		}
	}
	// Default to first item only when no match was found
	if (!found_match && g_list_model_get_n_items(G_LIST_MODEL(store)) > 0) {
		gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown), 0);
	}
	return dropdown;
}

void remmina_public_create_group(GtkGrid *grid, const gchar *group, gint row, gint rows, gint cols)
{
	TRACE_CALL(__func__);
	GtkWidget *widget;
	gchar *str;

	widget = gtk_label_new(NULL);
	gtk_widget_set_halign(GTK_WIDGET(widget), GTK_ALIGN_START);
	gtk_widget_set_valign(GTK_WIDGET(widget), GTK_ALIGN_CENTER);
	str = g_markup_printf_escaped("<b>%s</b>", group);
	gtk_label_set_markup(GTK_LABEL(widget), str);
	g_free(str);
	gtk_grid_attach(GTK_GRID(grid), widget, 0, row, 1, 2);

	widget = gtk_label_new(NULL);
	gtk_grid_attach(GTK_GRID(grid), widget, 0, row + 1, 1, 1);
}

gchar* remmina_public_dropdown_get_active_text(GtkDropDown *dropdown)
{
	// Get the key for the currently-selected item in the dropdown.
	// For key-value maps (created by remmina_public_create_dropdown_map), the
	// key is stored as "remmina-key" object-data. For plain string lists the
	// string itself is both the key and the display value.
	TRACE_CALL(__func__);
	gint selected;
	GListModel *model;
	GObject *obj;
	const gchar *key;
	gchar *label;
	gchar *text;
	gchar *result = NULL;

	selected = gtk_drop_down_get_selected(dropdown);
	model = gtk_drop_down_get_model(dropdown);
	obj = g_list_model_get_item(model, selected);

	if (!obj) {
		return NULL;
	}

	// Prefer the stored key over the display string
	if ((key = g_object_get_data(obj, "remmina-key")) != NULL) {
		result = g_strdup(key);
	} else 
	if (G_TYPE_CHECK_INSTANCE_TYPE(obj, GTK_TYPE_STRING_OBJECT)) {
		result = g_strdup(gtk_string_object_get_string(GTK_STRING_OBJECT(obj)));
	} else if ((label = g_object_get_data(obj, "label")) != NULL) {
		result = g_strdup(label);
	} else if ((text = g_object_get_data(obj, "text")) != NULL) {
		result = g_strdup(text);
	}

	g_object_unref(obj);
	return result;
}

gchar* remmina_public_dropdown_get_protocol_from_active_text(GtkDropDown *dropdown) {
	// In Protocol menu for new file window, dropdown text format is
	// "protocol_name - plugin_description"
	// Return the protocol name only
	TRACE_CALL(__func__);
	gchar *active_text;
	gchar *protocol = NULL;
	gchar **active_text_split;

	active_text = remmina_public_dropdown_get_active_text(dropdown);
	if (!active_text) {
		return NULL;
	}

	active_text_split = g_strsplit(active_text, " - ", 2);
	if (active_text_split != NULL && active_text_split[0] != NULL) {
		protocol = g_strdup(active_text_split[0]);
	}

	g_free(active_text);
	if (active_text_split) {
		g_strfreev(active_text_split);
	}

	return protocol;
}

gchar*
remmina_public_combine_path(const gchar *path1, const gchar *path2)
{
	TRACE_CALL(__func__);
	if (!path1 || path1[0] == '\0')
		return g_strdup(path2);
	if (path1[strlen(path1) - 1] == '/')
		return g_strdup_printf("%s%s", path1, path2);
	return g_strdup_printf("%s/%s", path1, path2);
}

gint remmina_public_open_unix_sock(const char *unixsock)
{
    struct sockaddr_un addr;
    int fd;

    if (strlen(unixsock) + 1 > sizeof(addr.sun_path)) {
		g_debug(_("Address is too long for UNIX socket_path: %s"), unixsock);
        return -1;
    }

    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, unixsock);

    if ((fd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) {
        g_debug(_("Creating UNIX socket failed: %s"), g_strerror(errno));
        return -1;
    }

    if (connect(fd, (struct sockaddr *)&addr, sizeof addr) < 0) {
        g_debug(_("Connecting to UNIX socket failed: %s"), g_strerror(errno));
        close(fd);
        return -1;
    }

    return fd;
}

void remmina_public_get_server_port_old(const gchar *server, gint defaultport, gchar **host, gint *port)
{
	TRACE_CALL(__func__);
	gchar *str, *ptr, *ptr2;

	str = g_strdup(server);

	if (str) {
		/* [server]:port format */
		ptr = strchr(str, '[');
		if (ptr) {
			ptr++;
			ptr2 = strchr(ptr, ']');
			if (ptr2) {
				*ptr2++ = '\0';
				if (*ptr2 == ':')
					defaultport = atoi(ptr2 + 1);
			}
			if (host)
				*host = g_strdup(ptr);
			if (port)
				*port = defaultport;
			g_free(str);
			g_debug ("(%s) - host: %s", __func__, *host);
			g_debug ("(%s) - port: %d", __func__, *port);
			return;
		}

		/* server:port format, IPv6 cannot use this format */
		ptr = strchr(str, ':');
		if (ptr) {
			ptr2 = strchr(ptr + 1, ':');
			if (ptr2 == NULL) {
				*ptr++ = '\0';
				defaultport = atoi(ptr);
			}
			/* More than one ':' means this is IPv6 address. Treat it as a whole address */
		}
	}

	if (host)
		*host = str;
	else
		g_free(str);
	if (port)
		*port = defaultport;

	g_debug ("(%s) - host: %s", __func__, *host);
	g_debug ("(%s) - port: %d", __func__, *port);
}

void remmina_public_get_server_port(const gchar *server, gint defaultport, gchar **host, gint *port)
{
	TRACE_CALL(__func__);

	const gchar *nul_terminated_server = NULL;
	if (server != NULL) {
		if(strstr(server, "ID:") != NULL) {
			g_debug ("(%s) - Using remmina_public_get_server_port_old to parse the repeater ID", __func__);
			remmina_public_get_server_port_old (server, defaultport, host, port);
			return;
		}

		GNetworkAddress *address;
		GError *err = NULL;

		nul_terminated_server = server;
		g_debug ("(%s) - Parsing server: %s, default port: %d", __func__, server, defaultport);
		address = (GNetworkAddress*)g_network_address_parse ((const gchar *)nul_terminated_server, defaultport, &err);

		if (address == NULL) {
			g_debug ("(%s) - Error converting server string: %s, with error: %s", __func__, nul_terminated_server, err->message);
			*host = NULL;
			if (err)
				g_error_free(err);
		} else {

			*host = g_strdup(g_network_address_get_hostname (address));
			*port = g_network_address_get_port (address);
			g_object_unref(address);
		}
	} else
		*host = NULL;

	if (port == 0)
		*port = defaultport;

	g_debug ("(%s) - host: %s", __func__, *host);
	g_debug ("(%s) - port: %d", __func__, *port);

	return;
}

gboolean remmina_public_get_xauth_cookie(const gchar *display, gchar **msg)
{
	TRACE_CALL(__func__);
	gchar *out = NULL;
	gchar *ptr;
	GError *error = NULL;
	gboolean ret;

	if (!display)
		display = gdk_display_get_name(gdk_display_get_default());

	gchar *quoted_display = g_shell_quote(display ? display : "");
	gchar *first_cmd = g_strdup_printf("xauth list %s", quoted_display);
	g_free(quoted_display);
	gchar *cmd = remmina_utils_get_flatpak_command(first_cmd);
	ret = g_spawn_command_line_sync(cmd, &out, NULL, NULL, &error);
	if (ret) {
		if ((ptr = g_strrstr(out, "MIT-MAGIC-COOKIE-1")) == NULL) {
			*msg = g_strdup_printf("xauth returns %s", out);
			ret = FALSE;
		}else{
			ptr += 19;
			while (*ptr == ' ')
				ptr++;
			*msg = g_strndup(ptr, 32);
		}
		g_free(out);
	}else{
		*msg = g_strdup(error ? error->message : "");
		if (error) {
			g_error_free(error);
		}
	}
	g_free(cmd);
	return ret;
}

gint remmina_public_open_xdisplay(const gchar *disp)
{
	TRACE_CALL(__func__);
	gchar *display;
	gchar *ptr;
	gint port;
	struct sockaddr_un addr;
	gint sock = -1;

	display = g_strdup(disp);
	ptr = g_strrstr(display, ":");
	if (ptr) {
		*ptr++ = '\0';
		/* Assume you are using a local display… might need to implement remote display in the future */
		if (display[0] == '\0' || strcmp(display, "unix") == 0) {
			port = atoi(ptr);
			sock = socket(AF_UNIX, SOCK_STREAM, 0);
			if (sock >= 0) {
				memset(&addr, 0, sizeof(addr));
				addr.sun_family = AF_UNIX;
				snprintf(addr.sun_path, sizeof(addr.sun_path), X_UNIX_SOCKET, port);
				if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
					close(sock);
					sock = -1;
				}
			}
		}
	}

	g_free(display);
	return sock;
}

/* Find hardware keycode for the requested keyval */
guint16 remmina_public_get_keycode_for_keyval(GdkDisplay *display, guint keyval)
{
	TRACE_CALL(__func__);
	GdkKeymapKey *keys = NULL;
	gint length = 0;
	guint16 keycode = 0;

	if (gdk_display_map_keyval(display, keyval, &keys, &length)) {
		if (length > 0){
			keycode = keys[0].keycode;
			g_free(keys);
		}
	}
	return keycode;
}

/* Load a GtkBuilder object from a filename */
GtkBuilder* remmina_public_gtk_builder_new_from_file(gchar *filename)
{
	TRACE_CALL(__func__);
	GError *err = NULL;
	gchar *ui_path = g_strconcat(REMMINA_RUNTIME_UIDIR, G_DIR_SEPARATOR_S, filename, NULL);
	GtkBuilder *builder = gtk_builder_new();
	gtk_builder_add_from_file(builder, ui_path, &err);
	if (err != NULL) {
		g_print("Error adding build from file. Error: %s", err->message);
		g_error_free(err);
	}
	g_free(ui_path);
	return builder;
}

/* Load a GtkBuilder object from a resource */
GtkBuilder* remmina_public_gtk_builder_new_from_resource(gchar *resource)
{
	TRACE_CALL(__func__);
	GError *err = NULL;
	GtkBuilder *builder = gtk_builder_new();
	gtk_builder_add_from_resource (builder, resource, &err);
	if (err != NULL) {
		g_print("Error adding build from resource. Error: %s", err->message);
		g_error_free(err);
	}
	return builder;
}

/* Validate the inserted value for a new resolution */
gboolean remmina_public_resolution_validation_func(const gchar *new_str, gchar **error)
{
	TRACE_CALL(__func__);
	gint i;
	gint width, height;
	gboolean splitted;
	gboolean result;

	width = 0;
	height = 0;
	splitted = FALSE;
	result = TRUE;
	for (i = 0; new_str[i] != '\0'; i++) {
		if (new_str[i] == 'x') {
			if (splitted) {
				result = FALSE;
				break;
			}
			splitted = TRUE;
			continue;
		}
		if (new_str[i] < '0' || new_str[i] > '9') {
			result = FALSE;
			break;
		}
		if (splitted) {
			height = 1;
		}else  {
			width = 1;
		}
	}

	if (width == 0 || height == 0)
		result = FALSE;

	if (!result)
		*error = g_strdup(_("Please enter format 'widthxheight'."));
	return result;
}

/* Used to send desktop notifications */
void remmina_public_send_notification(const gchar *notification_id,
				      const gchar *notification_title, const gchar *notification_message)
{
	TRACE_CALL(__func__);

	g_autoptr(GNotification) n = NULL;
	gint priority = G_NOTIFICATION_PRIORITY_NORMAL;
	guchar urgency = 1;
	gboolean sent_via_dbus = FALSE;

	n = g_notification_new(notification_title);
	g_notification_set_body(n, notification_message);
	if (g_strcmp0(notification_id, "remmina-security-trust-all-id") == 0) {
		g_debug("remmina_public_send_notification: We got a remmina-security-trust-all-id notification");
		priority = G_NOTIFICATION_PRIORITY_HIGH;
		urgency = 2;
		/** parameter 5 is the tab index for the security tab in the preferences
		 * TODO: Do not hardcode the parameter
		 * TODO: Do not hardcode implement DBus interface correctly of this won't work*/
		g_notification_set_default_action_and_target(n, "app.preferences", "i", 5);
		g_notification_add_button_with_target(n, _("Change security settings"), "app.preferences", "i", 5);
	}
#if GLIB_CHECK_VERSION(2, 42, 0)
	g_notification_set_priority(n, priority);
#endif

	// Send via org.freedesktop.Notifications so desktop notifications work even when
	// Remmina is installed in a non-standard prefix where org.gtk.Notifications cannot
	// resolve org.remmina.Remmina.desktop.
	g_autoptr(GDBusConnection) bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
	if (bus != NULL) {
		GVariantBuilder actions;
		GVariantBuilder hints;

		g_variant_builder_init(&actions, G_VARIANT_TYPE("as"));
		g_variant_builder_init(&hints, G_VARIANT_TYPE("a{sv}"));
		g_variant_builder_add(&hints, "{sv}", "urgency", g_variant_new_byte(urgency));
		g_variant_builder_add(&hints, "{sv}", "desktop-entry", g_variant_new_string(REMMINA_APP_ID));

		g_autoptr(GVariant) reply = g_dbus_connection_call_sync(
			bus,
			"org.freedesktop.Notifications",
			"/org/freedesktop/Notifications",
			"org.freedesktop.Notifications",
			"Notify",
			g_variant_new("(susssasa{sv}i)",
				      "Remmina",
				      (guint32)0,
				      REMMINA_APP_ID,
				      notification_title != NULL ? notification_title : "",
				      notification_message != NULL ? notification_message : "",
				      &actions,
				      &hints,
				      (gint32)-1),
			G_VARIANT_TYPE("(u)"),
			G_DBUS_CALL_FLAGS_NONE,
			-1,
			NULL,
			NULL);
		if (reply != NULL) {
			sent_via_dbus = TRUE;
		}
	}

	if (!sent_via_dbus) {
		GApplication *app = g_application_get_default();
		if (app != NULL) {
			g_application_send_notification(app, notification_id, n);
		}
	}
}

/* Replaces all occurrences of search in a new copy of string by replacement. */
gchar* remmina_public_str_replace(const gchar *string, const gchar *search, const gchar *replacement)
{
	TRACE_CALL(__func__);
	gchar *str, **arr;

	g_return_val_if_fail(string != NULL, NULL);
	g_return_val_if_fail(search != NULL, NULL);

	if (replacement == NULL)
		replacement = "";

	arr = g_strsplit(string, search, -1);
	if (arr != NULL && arr[0] != NULL)
		str = g_strjoinv(replacement, arr);
	else
		str = g_strdup(string);

	g_strfreev(arr);
	return str;
}

/* Replaces all occurrences of search in a new copy of string by replacement
 * and overwrites the original string */
gchar* remmina_public_str_replace_in_place(gchar *string, const gchar *search, const gchar *replacement)
{
	TRACE_CALL(__func__);
	gchar *new_string = remmina_public_str_replace(string, search, replacement);
	string = g_strdup(new_string);
	g_free(new_string);
	return string;
}

int remmina_public_split_resolution_string(const char *resolution_string, int *w, int *h)
{
	int lw, lh;

	if (resolution_string == NULL || resolution_string[0] == 0)
		return 0;
	if (sscanf(resolution_string, "%dx%d", &lw, &lh) != 2)
		return 0;
	*w = lw;
	*h = lh;
	return 1;
}

gboolean remmina_public_widget_is_dropdown_entry(GtkWidget *widget)
{
	gboolean has_dropdown = FALSE;
	gboolean has_entry = FALSE;
	GtkWidget* child;
	guint i;

	if (!GTK_IS_WIDGET(widget)) {
		return FALSE;
	}

	child = gtk_widget_get_first_child(widget);

	if (child == NULL) {
		return FALSE;
	}

	// There should only be 2 child widgets in dropdown entry
	i = 0;
	while (i < 2) {
		if (child == NULL) {
			break;
		}
		else if (GTK_IS_ENTRY(child)) {
			has_entry = TRUE;
		}
		else if (GTK_IS_DROP_DOWN(child)) {
			has_dropdown = TRUE;
		}
		child = gtk_widget_get_next_sibling(child);
		i++;
	}

	return has_entry && has_dropdown;
}
