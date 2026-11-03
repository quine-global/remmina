/*
 * Remmina - The GTK Remote Desktop Client
 * Copyright (C) 2010 Vic Lee
 * Copyright (C) 2014-2015 Antenore Gatta, Fabio Castelli, Giovanni Panozzo
 * Copyright (C) 2016-2023 Antenore Gatta, Giovanni Panozzo
 * Copyright (C) 2026 Hiroyuki Tanaka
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
 */

#include "config.h"

#include <glib/gi18n.h>

#include "remmina_icon.h"

#ifdef HAVE_LIBAPPINDICATOR
#include <libayatana-appindicator-glib/ayatana-appindicator.h>
#include "remmina_widget_pool.h"
#include "remmina_pref.h"
#include "remmina_exec.h"
#include "remmina_file.h"
#include "remmina_file_manager.h"
#include "remmina_plugin_manager.h"
#ifdef HAVE_LIBAVAHI_CLIENT
#include "remmina_avahi.h"
#endif
#include "remmina_dbusmenu.h"
#include "rcw.h"
#include "remmina_log.h"
#include "remmina/remmina_trace_calls.h"
#include "remmina_sysinfo.h"

typedef struct _RemminaIcon {
	AppIndicator *	icon;
	gboolean	indicator_connected;
#ifdef HAVE_LIBAVAHI_CLIENT
	RemminaAvahi *	avahi;
#endif
	guint32		popup_time;
	gchar *		autostart_file;

	GMenu *		menu;
	GSimpleActionGroup *actions;
} RemminaIcon;

static RemminaIcon remmina_icon = { 0 };

static void remmina_icon_on_action_main(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	remmina_exec_command(REMMINA_COMMAND_MAIN, NULL);
}

static void remmina_icon_on_action_preferences(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	remmina_exec_command(REMMINA_COMMAND_PREF, "2");
}

static void remmina_icon_on_action_about(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	remmina_exec_command(REMMINA_COMMAND_ABOUT, NULL);
}

static void remmina_icon_on_action_new(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	remmina_exec_command(REMMINA_COMMAND_NEW, NULL);
}

static void remmina_icon_on_action_quit(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	remmina_application_condexit(REMMINA_CONDEXIT_ONQUIT);
}

static void remmina_icon_on_action_connect(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	if (param) {
		const gchar *filename = g_variant_get_string(param, NULL);
		remmina_exec_command(REMMINA_COMMAND_CONNECT, filename);
	}
}

#ifdef HAVE_LIBAVAHI_CLIENT
static void remmina_icon_on_action_avahi_toggle(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	GVariant *state = g_action_get_state(G_ACTION(action));
	gboolean active = !g_variant_get_boolean(state);
	g_variant_unref(state);

	g_simple_action_set_state(action, g_variant_new_boolean(active));

	if (!remmina_icon.avahi){
		return;
	}

	if (active) {
		remmina_pref.applet_enable_avahi = TRUE;
		if (!remmina_icon.avahi->started){
			remmina_avahi_start(remmina_icon.avahi);
		}
	} else {
		remmina_pref.applet_enable_avahi = FALSE;
		remmina_avahi_stop(remmina_icon.avahi);
	}
	remmina_pref_save();
}
#endif


void remmina_icon_populate_menu(void)
{
	TRACE_CALL(__func__);
	GMenu *menu;
	GMenu *connections_section;
	GMenu *actions_section;
	GMenu *bottom_section;
	GSimpleActionGroup *action_group;
	gchar *remmina_data_dir;
	GDir *dir;
	const gchar *name;
	gchar filename[PATH_MAX];

	if (!remmina_icon.icon || remmina_pref.disable_tray_icon){
		return;
	}

	menu = g_menu_new();
	action_group = g_simple_action_group_new();

	connections_section = g_menu_new();
	remmina_data_dir = remmina_file_get_datadir();
	dir = g_dir_open(remmina_data_dir, 0, NULL);
	if (dir != NULL) {
		gint count = 0;
		while ((name = g_dir_read_name(dir)) != NULL) {
			if (!g_str_has_suffix(name, ".remmina"))
				continue;
			g_snprintf(filename, sizeof(filename), "%s/%s", remmina_data_dir, name);

			GKeyFile *gkeyfile = g_key_file_new();
			if (!g_key_file_load_from_file(gkeyfile, filename, G_KEY_FILE_NONE, NULL)) {
				g_key_file_free(gkeyfile);
				continue;
			}

			gchar *conn_name = g_key_file_get_string(gkeyfile, "remmina", "name", NULL);
			gchar *protocol = g_key_file_get_string(gkeyfile, "remmina", "protocol", NULL);
			gboolean ssh = g_key_file_get_boolean(gkeyfile, "remmina", "ssh_tunnel_enabled", NULL);
			g_key_file_free(gkeyfile);

			if (!conn_name) {
				g_free(protocol);
				continue;
			}

			// Create a unique action name for this connection
			gchar *action_name = g_strdup_printf("connect-%d", count);
			gchar *detailed_action = g_strdup_printf("app.%s", action_name);

			//Get icon name from plugin
			gchar *icon_name = NULL;
			RemminaProtocolPlugin *plugin = (RemminaProtocolPlugin *)
				remmina_plugin_manager_get_plugin(REMMINA_PLUGIN_TYPE_PROTOCOL, protocol);
			if (plugin) {
				icon_name = g_strdup(ssh ? plugin->icon_name_ssh : plugin->icon_name);
			}
			if (!icon_name){
				icon_name = g_strconcat(REMMINA_APP_ID, "-symbolic", NULL);
			}

			GMenuItem *item = g_menu_item_new(conn_name, NULL);
			g_menu_item_set_action_and_target(item, "app.connect", "s", filename);
			GIcon *gicon = g_themed_icon_new(icon_name);
			g_menu_item_set_icon(item, gicon);
			g_object_unref(gicon);
			g_menu_append_item(connections_section, item);
			g_object_unref(item);

			g_free(action_name);
			g_free(detailed_action);
			g_free(conn_name);
			g_free(protocol);
			g_free(icon_name);
			count++;
		}
		g_dir_close(dir);
	}
	g_free(remmina_data_dir);

	g_menu_append_section(menu, NULL, G_MENU_MODEL(connections_section));
	g_object_unref(connections_section);

	actions_section = g_menu_new();

	if (remmina_pref.applet_new_ontop) {
		GMenuItem *new_item = g_menu_item_new(_("New Connection"), "app.new-connection");
		GIcon *new_icon = g_themed_icon_new(REMMINA_APP_ID "-symbolic");
		g_menu_item_set_icon(new_item, new_icon);
		g_object_unref(new_icon);
		g_menu_append_item(actions_section, new_item);
		g_object_unref(new_item);
	}

	g_menu_append(actions_section, _("Open Main Window"), "app.open-main");
	g_menu_append(actions_section, _("Preferences"), "app.preferences");
	g_menu_append(actions_section, _("About"), "app.about");

	if (!remmina_pref.applet_new_ontop) {
		GMenuItem *new_item = g_menu_item_new(_("New Connection"), "app.new-connection");
		GIcon *new_icon = g_themed_icon_new(REMMINA_APP_ID "-symbolic");
		g_menu_item_set_icon(new_item, new_icon);
		g_object_unref(new_icon);
		g_menu_append_item(actions_section, new_item);
		g_object_unref(new_item);
	}

	g_menu_append_section(menu, NULL, G_MENU_MODEL(actions_section));
	g_object_unref(actions_section);

	bottom_section = g_menu_new();

#ifdef HAVE_LIBAVAHI_CLIENT
	if (remmina_icon.avahi) {
		GMenuItem *avahi_item = g_menu_item_new(_("Enable Service Discovery"), "app.avahi-toggle");
		g_menu_append_item(bottom_section, avahi_item);
		g_object_unref(avahi_item);
	}
#endif

	g_menu_append(bottom_section, _("Quit"), "app.quit");
	g_menu_append_section(menu, NULL, G_MENU_MODEL(bottom_section));
	g_object_unref(bottom_section);

	static const GActionEntry entries[] = {
		{ "open-main",      remmina_icon_on_action_main, NULL, NULL, NULL },
		{ "preferences",    remmina_icon_on_action_preferences, NULL, NULL, NULL },
		{ "about",          remmina_icon_on_action_about, NULL, NULL, NULL },
		{ "new-connection", remmina_icon_on_action_new, NULL, NULL, NULL },
		{ "quit",           remmina_icon_on_action_quit, NULL, NULL, NULL },
		{ "connect",        remmina_icon_on_action_connect, "s", NULL, NULL },
	};
	g_action_map_add_action_entries(G_ACTION_MAP(action_group), entries, G_N_ELEMENTS(entries), NULL);

#ifdef HAVE_LIBAVAHI_CLIENT
	if (remmina_icon.avahi) {
		GSimpleAction *avahi_action = g_simple_action_new_stateful(
			"avahi-toggle", NULL,
			g_variant_new_boolean(remmina_pref.applet_enable_avahi));
		g_signal_connect(avahi_action, "change-state",
				 G_CALLBACK(remmina_icon_on_action_avahi_toggle), NULL);
		g_action_map_add_action(G_ACTION_MAP(action_group), G_ACTION(avahi_action));
		g_object_unref(avahi_action);
	}
#endif

	app_indicator_set_menu(remmina_icon.icon, menu);
	app_indicator_set_actions(remmina_icon.icon, action_group);

	// Export via com.canonical.dbusmenu 
	GDBusConnection *conn = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
	if (conn) {
		remmina_dbusmenu_export(conn,
			"/org/ayatana/appindicator/remmina_icon",
			G_MENU_MODEL(menu),
			G_ACTION_GROUP(action_group));
		g_object_unref(conn);
	}

	if (remmina_icon.menu){
		g_object_unref(remmina_icon.menu);
	}
	remmina_icon.menu = menu;

	if (remmina_icon.actions){
		g_object_unref(remmina_icon.actions);
	}
	remmina_icon.actions = action_group;
}


void remmina_icon_destroy(void)
{
	TRACE_CALL(__func__);
	if (remmina_icon.icon) {
		app_indicator_set_status(remmina_icon.icon, APP_INDICATOR_STATUS_PASSIVE);
		remmina_icon.icon = NULL;
	}
#ifdef HAVE_LIBAVAHI_CLIENT
	if (remmina_icon.avahi) {
		remmina_avahi_free(remmina_icon.avahi);
		remmina_icon.avahi = NULL;
	}
#endif
	remmina_dbusmenu_unexport();

	if (remmina_icon.menu) {
		g_object_unref(remmina_icon.menu);
		remmina_icon.menu = NULL;
	}
	if (remmina_icon.actions) {
		g_object_unref(remmina_icon.actions);
		remmina_icon.actions = NULL;
	}
	if (remmina_icon.autostart_file) {
		g_free(remmina_icon.autostart_file);
		remmina_icon.autostart_file = NULL;
	}
}

gboolean remmina_icon_is_available(void)
{
	TRACE_CALL(__func__);

	if (!remmina_icon.icon){
		return FALSE;
	}
	if (remmina_pref.disable_tray_icon){
		return FALSE;
	}

	return TRUE;
}

static void remmina_icon_connection_changed_cb(AppIndicator *indicator, gboolean connected, gpointer data)
{
	TRACE_CALL(__func__);
	REMMINA_DEBUG("Indicator connection changed to: %d", connected);
	remmina_icon.indicator_connected = connected;
}

static void remmina_icon_save_autostart_file(GKeyFile *gkeyfile);
static void remmina_icon_create_autostart_file(void);

void remmina_icon_init(void)
{
	TRACE_CALL(__func__);

	gchar remmina_panel[29];
	gboolean sni_supported;

	g_stpcpy(remmina_panel, "org.remmina.Remmina-status");

	sni_supported = remmina_sysinfo_is_appindicator_available();

	g_autofree gchar *wmnameu = remmina_sysinfo_get_wm_name();
	g_autofree gchar *wmname = wmnameu ? g_ascii_strdown(wmnameu, -1) : g_strdup("unknown");
	g_autofree gchar *msg = g_strconcat(
		_("StatusNotifier/Appindicator support in \u201c"),
		wmname,
		"\u201d:",
		NULL);

	if (sni_supported) {
		REMMINA_INFO(_("%s your desktop does support it"), msg);
		REMMINA_INFO(_("%s and Remmina has built-in (compiled) support for libappindicator."), msg);
	} else {
		REMMINA_INFO(_("%s not supported natively by your Desktop Environment."), msg);
	}

	if (!remmina_icon.icon && !remmina_pref.disable_tray_icon) {
		remmina_icon.icon = app_indicator_new("remmina-icon", remmina_panel, APP_INDICATOR_CATEGORY_APPLICATION_STATUS);
		app_indicator_set_status(remmina_icon.icon, APP_INDICATOR_STATUS_ACTIVE);
		app_indicator_set_title(remmina_icon.icon, "Remmina");
		remmina_icon_populate_menu();
	} else if (remmina_icon.icon) {
		app_indicator_set_status(remmina_icon.icon, remmina_pref.disable_tray_icon ?
					 APP_INDICATOR_STATUS_PASSIVE : APP_INDICATOR_STATUS_ACTIVE);
		app_indicator_set_icon(remmina_icon.icon, remmina_panel, NULL);
	}

	if (remmina_icon.icon) {
		if (g_getenv("SNAP") != NULL) {
			gchar *snap_icons_path = g_strdup_printf("%s/usr/share/icons", g_getenv("SNAP"));
			app_indicator_set_icon_theme_path(remmina_icon.icon, snap_icons_path);
			g_free(snap_icons_path);
		} else {
			app_indicator_set_icon_theme_path(remmina_icon.icon,
				REMMINA_RUNTIME_DATADIR G_DIR_SEPARATOR_S "icons");
		}
		remmina_icon.indicator_connected = TRUE;
	}
#ifdef HAVE_LIBAVAHI_CLIENT
	if (!remmina_icon.avahi){
		remmina_icon.avahi = remmina_avahi_new();
	}
	if (remmina_icon.avahi) {
		if (remmina_pref.applet_enable_avahi) {
			if (!remmina_icon.avahi->started){
				remmina_avahi_start(remmina_icon.avahi);
			}
		} else {
			remmina_avahi_stop(remmina_icon.avahi);
		}
	}
#endif
	if (!remmina_icon.autostart_file && !remmina_pref.disable_tray_icon) {
		remmina_icon.autostart_file = g_strdup_printf("%s/.config/autostart/remmina-applet.desktop", g_get_home_dir());
		remmina_icon_create_autostart_file();
	}
	if (remmina_icon.icon && sni_supported) {
		g_signal_connect(G_OBJECT(remmina_icon.icon), "connection-changed", G_CALLBACK(remmina_icon_connection_changed_cb), NULL);
	}
}

static void remmina_icon_save_autostart_file(GKeyFile *gkeyfile)
{
	TRACE_CALL(__func__);
	gchar *content;
	gsize length;

	content = g_key_file_to_data(gkeyfile, &length, NULL);
	if (remmina_icon.autostart_file != NULL) {
		g_file_set_contents(remmina_icon.autostart_file, content, length, NULL);
	}
	else {
		REMMINA_WARNING("Cannot save remmina icon autostart file. Uncheck Preferences -> Applet -> No Tray Icon to recreate it.");
	}
	g_free(content);
}

static void remmina_icon_create_autostart_file(void)
{
	TRACE_CALL(__func__);

	gchar *autostart_dir;
	autostart_dir = g_strdup_printf("%s/.config/autostart", g_get_home_dir());

	// If autostart file already exists, return
	// If not, check if the autostart directory exists
	if (g_file_test(remmina_icon.autostart_file, G_FILE_TEST_EXISTS)) {
		g_free(autostart_dir);
		return;
	}
	else if (!g_file_test(autostart_dir, G_FILE_TEST_IS_DIR)) {
		gint result = g_mkdir_with_parents(autostart_dir, 0755);
		if (result != 0) {
			REMMINA_WARNING("Unable to create autostart directory and autostart file.");
			g_free(autostart_dir);
			return;
		}
	}

	GKeyFile *gkeyfile;

	gkeyfile = g_key_file_new();
	g_key_file_set_string(gkeyfile, "Desktop Entry", "Version", "1.0");
	g_key_file_set_string(gkeyfile, "Desktop Entry", "Name", _("Remmina Applet"));
	g_key_file_set_string(gkeyfile, "Desktop Entry", "Comment", _("Connect to remote desktops through the applet menu"));
	g_key_file_set_string(gkeyfile, "Desktop Entry", "Icon", REMMINA_CLASS_ID);
	if (getenv("FLATPAK_ID")){
		g_key_file_set_string(gkeyfile, "Desktop Entry", "Exec", "flatpak run org.remmina.Remmina -i");
	}
	else{
		g_key_file_set_string(gkeyfile, "Desktop Entry", "Exec", "remmina -i");
	}
	g_key_file_set_boolean(gkeyfile, "Desktop Entry", "Terminal", FALSE);
	g_key_file_set_string(gkeyfile, "Desktop Entry", "Type", "Application");
	g_key_file_set_boolean(gkeyfile, "Desktop Entry", "Hidden", FALSE);
	remmina_icon_save_autostart_file(gkeyfile);
	g_key_file_free(gkeyfile);
	g_free(autostart_dir);
}

gboolean remmina_icon_is_autostart(void)
{
	TRACE_CALL(__func__);
	GKeyFile *gkeyfile;
	gboolean b;

	gkeyfile = g_key_file_new();

	if (remmina_icon.autostart_file != NULL) {
		g_key_file_load_from_file(gkeyfile, remmina_icon.autostart_file, G_KEY_FILE_NONE, NULL);
	}
	else {
		REMMINA_WARNING("Cannot load remmina icon autostart file. Uncheck Preferences -> Applet -> No Tray Icon to recreate it.");
	}

	b = !g_key_file_get_boolean(gkeyfile, "Desktop Entry", "Hidden", NULL);
	g_key_file_free(gkeyfile);
	return b;
}

void remmina_icon_set_autostart(gboolean autostart)
{
	TRACE_CALL(__func__);
	GKeyFile *gkeyfile;
	gboolean b;

	if (remmina_icon.autostart_file != NULL) {
		gkeyfile = g_key_file_new();
		g_key_file_load_from_file(gkeyfile, remmina_icon.autostart_file, G_KEY_FILE_NONE, NULL);
		b = !g_key_file_get_boolean(gkeyfile, "Desktop Entry", "Hidden", NULL);
		if (b != autostart) {
			g_key_file_set_boolean(gkeyfile, "Desktop Entry", "Hidden", !autostart);
			g_key_file_set_string(gkeyfile, "Desktop Entry", "Name", _("Remmina Applet"));
			g_key_file_set_string(gkeyfile, "Desktop Entry", "Comment", _("Connect to remote desktops through the applet menu"));
			remmina_icon_save_autostart_file(gkeyfile);
			g_key_file_free(gkeyfile);
		}
	}
	else {
		REMMINA_WARNING("Cannot load remmina icon autostart file. Uncheck Preferences -> Applet -> No Tray Icon to recreate it.");
	}
}

#else

void remmina_icon_init(void) {};
void remmina_icon_destroy(void) {};
gboolean remmina_icon_is_available(void) {return FALSE;};
void remmina_icon_populate_menu(void) {};
void remmina_icon_set_autostart(gboolean autostart) {} ;
gboolean remmina_icon_is_autostart(void) {return FALSE;};
#endif
