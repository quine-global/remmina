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

#ifdef GDK_WINDOWING_X11
#include <cairo/cairo-xlib.h>
#else
#include <cairo/cairo.h>
#endif
#include <ctype.h>
#include <gdk/gdk.h>
#include <gdk/gdkkeysyms.h>
#include <glib/gi18n.h>
#include <stdlib.h>

#include "remmina.h"
#include "remmina_main.h"
#include "rcw.h"
#include "remmina_file.h"
#include "remmina_file_editor.h"
#include "remmina_file_manager.h"
#include "remmina_log.h"
#include "remmina_message_panel.h"
#include "remmina_ext_exec.h"
#include "remmina_plugin_manager.h"
#include "remmina_pref.h"
#include "remmina_theme.h"
#include "remmina_protocol_widget.h"
#include "remmina_public.h"
#include "remmina_scrolled_viewport.h"
#include "remmina_unlock.h"
#include "remmina_utils.h"
#include "remmina_widget_pool.h"
#include "rcw_platform.h"
#include "remmina/remmina_trace_calls.h"

#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/wayland/gdkwayland.h>
#endif


#define DEBUG_KB_GRABBING 0
#include "remmina_exec.h"

gchar *remmina_pref_file;
RemminaPref remmina_pref;

G_DEFINE_TYPE(RemminaConnectionWindow, rcw, GTK_TYPE_WINDOW)

#define MOTION_TIME 100

#define IS_WAYLAND(widget) (GDK_IS_WAYLAND_DISPLAY(gtk_widget_get_display(GTK_WIDGET(widget))))

/* default timeout used to hide the floating toolbar when switching profile */
#define TB_HIDE_TIME_TIME 1500

#define FULL_SCREEN_TARGET_MONITOR_UNDEFINED -1
#define FULL_SCREEN_TARGET_MONITOR_ZERO -2

struct _RemminaConnectionWindowPriv {
	GtkNotebook *				notebook;
	GtkWidget *					floating_toolbar_widget;
	GtkWidget *					overlay;
	GtkWidget *					revealer;
	GtkWidget *					overlay_ftb_overlay;
	GtkWidget *					overlay_ftb_fr;
	gint						ftb_move_horiz;
	gint						ftb_move_vert;

	GPtrArray * 				multimon_areas;
	gint					    multimon_main_monitor;
	gdouble						floating_toolbar_opacity;

	/* Various delayed and timer event source ids */
	guint						acs_eventsourceid;              // timeout
	guint						spf_eventsourceid;              // idle
	guint						delayed_grab_eventsourceid;
	guint						grab_retry_eventsourceid;       // timeout
	guint						ftb_show_eventsource;           // timeout
	guint						ftb_hide_eventsource;           // timeout
	guint						tar_eventsource;                // timeout
	guint						hidetb_eventsource;             // timeout
	guint						dwp_eventsourceid;              // timeout

	GtkWidget *					toolbar;
	GtkWidget *					grid;

	/* Toolitems that need to be handled */
	GtkButton*					toolitem_menu;
	GtkButton *					toolitem_autofit;
	GtkButton *					toolitem_fullscreen;
	GtkButton *					toolitem_switch_page;
	GtkButton *					toolitem_dynres;
	GtkButton *					toolitem_viewonly;
	GtkButton *					toolitem_scale;
	GtkButton *					toolitem_grab;
	GtkButton *					toolitem_multimon;
	GtkButton *					toolitem_preferences;
	GtkButton *					toolitem_tools;
	GtkButton *					toolitem_new;
	GtkButton *					toolitem_duplicate;
	GtkButton *					toolitem_screenshot;
	GtkButton *					toolitem_creds;
	GtkButton *					toolitem_invert_scroll;
	GtkWidget *					fullscreen_option_button;
	GtkWidget *					fullscreen_scaler_button;
	GtkWidget *					scaler_option_button;
	GtkButton *					toolitem_edit_pref;
	


	GtkWidget *					pin_button;
	gboolean					pin_down;

	gboolean					sticky;
	gboolean					in_popdown;

	/* Flag to turn off toolbar signal handling when toolbar is
	 * reconfiguring, usually due to a tab switch */
	gboolean					toolbar_is_reconfiguring;

	/* This is the current view mode, i.e. VIEWPORT_FULLSCREEN_MODE,
	 * as saved on the "viwemode" profile preference file */
	gint						view_mode;
	gboolean					multi_mon;

	/* Status variables used when in fullscreen mode. Needed
	 * to restore a fullscreen mode after coming from scrolled */
	gint						fss_view_mode;
	/* Status variables used when in scrolled window mode. Needed
	 * to restore a scrolled window mode after coming from fullscreen */
	gint						ss_width, ss_height;
	gboolean					ss_maximized;
	GdkMonitor*					active_monitor;

	gint						grab_realize_source_id;
	gboolean					grab_pending_status;
	gboolean					grab_current_status;

	gboolean					hostkey_activated;
	gboolean					hostkey_used;

	RemminaConnectionWindowOnDeleteConfirmMode	on_delete_confirm_mode;
};

typedef struct _RemminaConnectionObject {
	RemminaConnectionWindow *	cnnwin;
	RemminaFile *			remmina_file;

	GtkWidget *			proto;
	GtkWidget *			aspectframe;
	GtkWidget *			viewport;

	GtkWidget *			scrolled_container;
	GtkWidget *			tab_page;

	gboolean			plugin_can_scale;

	gboolean			connected;
	gboolean			dynres_unlocked;
	GtkWidget *			toolbar_menu;
	GtkWidget *			preference_menu;
	GMenu *				connections_menu;
	GSimpleActionGroup*	action_group;

	gulong				deferred_open_size_allocate_handler;
} RemminaConnectionObject;

G_DEFINE_TYPE(MultimonWindow, multimon_window, GTK_TYPE_WINDOW)

enum {
	TOOLBARPLACE_SIGNAL,
	LAST_SIGNAL
};

static guint rcw_signals[LAST_SIGNAL] =
{ 0 };

static RemminaConnectionWindow *rcw_create_scrolled(gint width, gint height, gboolean maximize);
static RemminaConnectionWindow *rcw_create_fullscreen(GtkWindow *old, gint view_mode);
static gboolean rcw_hostkey_func(RemminaProtocolWidget *gp, guint keyval, gboolean release);
static GtkWidget *rco_create_tab_page(RemminaConnectionObject *cnnobj);
static GtkWidget *rco_create_tab_label(RemminaConnectionObject *cnnobj);
static GtkWidget *nb_find_page_by_cnnobj(GtkNotebook *notebook, RemminaConnectionObject *cnnobj);
static void rco_change_scalemode(RemminaConnectionObject *cnnobj, gboolean bdyn, gboolean bscale);

void rcw_grab_focus(RemminaConnectionWindow *cnnwin);
static GtkWidget *rcw_create_toolbar(RemminaConnectionWindow *cnnwin, gint mode, gboolean is_floating);
static void rcw_place_toolbar(GtkBox *toolbar, GtkGrid *grid, GtkWidget *sibling, int toolbar_placement);
static void rco_update_toolbar(RemminaConnectionObject *cnnobj);
static void rcw_keyboard_grab_request(RemminaConnectionObject *cnnobj, gboolean want_grab);
static void rcw_keyboard_grab(RemminaConnectionWindow *cnnwin);
static void rcw_run_feature(GSimpleAction *action, GVariant *param, gpointer data);
static void rcw_toolbar_menu_on_launch_item(GSimpleAction *action, GVariant *param, gpointer data);
static void rcw_handle_keystrokes(GSimpleAction *action, GVariant *param, gpointer data);
static void rco_switch_page_activate(GSimpleAction *action, GVariant *param, gpointer data);
static void rcw_toolbar_creds_send_username(GSimpleAction *action, GVariant *param, gpointer data);
static void rcw_toolbar_creds_send_password(GSimpleAction *action, GVariant *param, gpointer data);
static GtkWidget *rcw_append_new_page(RemminaConnectionWindow *cnnwin, RemminaConnectionObject *cnnobj);
static void rcw_toolbar_preferences_check(RemminaConnectionObject *cnnobj, GSimpleActionGroup* actions, const RemminaProtocolFeature *feature,
	const gchar *domain, gboolean enabled);
static GMenu* rcw_toolbar_preferences_radio(RemminaConnectionObject *cnnobj, RemminaFile *remminafile,
	 GSimpleActionGroup* actions, const RemminaProtocolFeature *feature, const gchar *domain, gboolean enabled, gchar* group);

static GActionEntry rcw_actions[] = {
	{ "feature",	 rcw_run_feature,	 NULL, NULL, NULL },
	{ "keystrokes",	 rcw_handle_keystrokes,	 NULL, NULL, NULL },
	{ "launch",	 rcw_toolbar_menu_on_launch_item,	 NULL, NULL, NULL },
	{ "switch",	 rco_switch_page_activate,	 NULL, NULL, NULL },
	{ "insert_username", rcw_toolbar_creds_send_username, NULL, NULL, NULL },
	{ "insert_password", rcw_toolbar_creds_send_password, NULL, NULL, NULL },
};

static void rcw_create_widget_areas(RemminaConnectionObject*cnnobj);
static gboolean rcw_is_any_multimon_window_active(RemminaConnectionWindow*cnnwin);
static void rcw_show_widget_areas(RemminaConnectionWindow*priv);
static void rcw_iconify_widget_areas(RemminaConnectionWindow*priv);
static void rcw_restore_widget_areas(RemminaConnectionWindow*priv);
static void rcw_dispose_widget_areas(RemminaConnectionWindowPriv*priv);

static void rcw_class_init(RemminaConnectionWindowClass *klass)
{
	TRACE_CALL(__func__);
	GtkCssProvider *provider;

	provider = gtk_css_provider_new();

	/* It’s important to remove padding, border and shadow from GtkViewport or
	 * we will never know its internal area size, because GtkViweport::viewport_get_view_allocation,
	 * which returns the internal size of the GtkViewport, is private and we cannot access it */
	gtk_css_provider_load_from_string(provider,
					"#remmina-cw-viewport, #remmina-cw-aspectframe {\n"
					"  padding:0;\n"
					"  border:0;\n"
					"  background-color: black;\n"
					"}\n"
					"GtkDrawingArea {\n"
					"}\n"
					"#remmina-connection-window-fullscreen {\n"
					"  border-color: black;\n"
					"  background-color: black;\n"
					"}\n"
					"#remmina-small-button {\n"
					"  outline-offset: 0;\n"
					"  outline-width: 0;\n"
					"  padding: 0;\n"
					"  border: 0;\n"
					"}\n"
					"#remmina-pin-button {\n"
					"  outline-offset: 0;\n"
					"  outline-width: 0;\n"
					"  padding: 2px;\n"
					"  border: 0;\n"
					"}\n"
					"#remmina-tab-page {\n"
					"  background-color: black;\n"
					"}\n"
					".remmina-active-terminal-pane {\n"
					"  border: 1px solid #3584e4;\n"
					"}\n"
					"#remmina-scrolled-container {\n"
					"}\n"
					"#remmina-scrolled-container.undershoot {\n"
					"  background: none;\n"
					"}\n"
					"#ftbbox-upper {\n"
					"  background-color: white;\n"
					"  color: black;\n"
					"  border-style: none solid solid solid;\n"
					"  border-width: 1px;\n"
					"  border-radius: 4px;\n"
					"  padding: 0px;\n"
					"}\n"
					"#ftbbox-lower {\n"
					"  background-color: white;\n"
					"  color: black;\n"
					"  border-style: solid solid none solid;\n"
					"  border-width: 1px;\n"
					"  border-radius: 4px;\n"
					"  padding: 0px;\n"
					"}\n"
					"#ftb-handle {\n"
					"}\n"
					".message_panel {\n"
					"  border: 0px solid;\n"
					"  padding: 20px 20px 20px 20px;\n"
					"}\n"
					".message_panel entry {\n"
					"  background-image: none;\n"
					"  border-width: 4px;\n"
					"  border-radius: 8px;\n"
					"}\n"
					".message_panel .title_label {\n"
					"  font-size: 2em; \n"
					"}\n"
					);



	gtk_style_context_add_provider_for_display(gdk_display_get_default(),
						  GTK_STYLE_PROVIDER(provider),
						  GTK_STYLE_PROVIDER_PRIORITY_APPLICATION); 
	g_object_unref(provider);

	/* Define a signal used to notify all rcws of toolbar move */
	rcw_signals[TOOLBARPLACE_SIGNAL] = g_signal_new("toolbar-place", G_TYPE_FROM_CLASS(klass),
							G_SIGNAL_RUN_LAST | G_SIGNAL_ACTION, G_STRUCT_OFFSET(RemminaConnectionWindowClass, toolbar_place), NULL, NULL,
							g_cclosure_marshal_VOID__VOID, G_TYPE_NONE, 0);
}

static RemminaConnectionObject *rcw_get_cnnobj_at_page(RemminaConnectionWindow *cnnwin, gint npage)
{
	GtkWidget *po;
	RemminaConnectionObject *active_cnn;

	if (!cnnwin->priv->notebook)
		return NULL;
	po = gtk_notebook_get_nth_page(GTK_NOTEBOOK(cnnwin->priv->notebook), npage);
	if (!po)
		return NULL;
	active_cnn = g_object_get_data(G_OBJECT(po), "active-cnnobj");
	if (active_cnn){
		return active_cnn;
	}
	return g_object_get_data(G_OBJECT(po), "cnnobj");
}

void rcw_set_active_pane(RemminaConnectionWindow *cnnwin, RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	if (!cnnwin || !cnnobj)
		return;

	GtkWidget *page = cnnobj->tab_page ? cnnobj->tab_page : (cnnwin->priv && cnnwin->priv->notebook ? nb_find_page_by_cnnobj(cnnwin->priv->notebook, cnnobj) : NULL);
	if (!page)
		return;

	RemminaConnectionObject *prev_active = g_object_get_data(G_OBJECT(page), "active-cnnobj");
	if (prev_active == cnnobj)
		return;

	g_object_set_data(G_OBJECT(page), "active-cnnobj", cnnobj);

	// Update CSS highlight
	GList *list = g_object_get_data(G_OBJECT(page), "cnnobj-list");
	guint len = g_list_length(list);
	for (GList *l = list; l != NULL; l = l->next) {
		RemminaConnectionObject *co = (RemminaConnectionObject *)l->data;
		if (co && co->scrolled_container) {
			GtkStyleContext *ctx = gtk_widget_get_style_context(co->scrolled_container);
			if (co == cnnobj && len > 1) {
				gtk_style_context_add_class(ctx, "remmina-active-terminal-pane");
			} else {
				gtk_style_context_remove_class(ctx, "remmina-active-terminal-pane");
			}
		}
	}

	// Update toolbar for the newly active pane
	rco_update_toolbar(cnnobj);
}

void rcw_set_active_pane_for_protocol_widget(RemminaProtocolWidget *gp)
{
	if (gp && gp->cnnobj && gp->cnnobj->cnnwin) {
		rcw_set_active_pane(gp->cnnobj->cnnwin, gp->cnnobj);
	}
}

static RemminaConnectionObject *rcw_get_visible_cnnobj(RemminaConnectionWindow *cnnwin)
{
	gint np;

	if (cnnwin != NULL && cnnwin->priv != NULL && cnnwin->priv->notebook != NULL) {
		np = gtk_notebook_get_current_page(GTK_NOTEBOOK(cnnwin->priv->notebook));
		if (np < 0)
			return NULL;
		return rcw_get_cnnobj_at_page(cnnwin, np);
	} else {
		return NULL;
	}
}

static RemminaScaleMode get_current_allowed_scale_mode(RemminaConnectionObject *cnnobj, gboolean *dynres_avail, gboolean *scale_avail)
{
	TRACE_CALL(__func__);
	RemminaScaleMode scalemode;
	gboolean plugin_has_dynres, plugin_can_scale, is_multimon;

	scalemode = remmina_protocol_widget_get_current_scale_mode(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));

	plugin_has_dynres = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
									  REMMINA_PROTOCOL_FEATURE_TYPE_DYNRESUPDATE);

	is_multimon = remmina_protocol_widget_get_multimon(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));

	plugin_can_scale = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
									 REMMINA_PROTOCOL_FEATURE_TYPE_SCALE);

	/* force switch scale mode when auto and unlocked */
	if (remmina_pref.start_dynres && plugin_has_dynres && cnnobj->dynres_unlocked && scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_NONE) {
		rco_change_scalemode(cnnobj, TRUE, FALSE);
		scalemode = remmina_protocol_widget_get_current_scale_mode(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));
	}

	if (is_multimon && scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_NONE) {
		scalemode = REMMINA_PROTOCOL_WIDGET_SCALE_MODE_DYNRES;
	}

	/* Forbid scalemode REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED when not possible */
	if (!plugin_can_scale && scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED)
		scalemode = REMMINA_PROTOCOL_WIDGET_SCALE_MODE_NONE;

	if (scale_avail)
		*scale_avail = plugin_can_scale;
	if (dynres_avail)
		*dynres_avail = (plugin_has_dynres && cnnobj->dynres_unlocked);

	return scalemode;
}


static void rcw_update_pin(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	if (cnnwin->priv->pin_down)
		gtk_button_set_icon_name(GTK_BUTTON(cnnwin->priv->pin_button), "org.remmina.Remmina-pin-down-symbolic");
	else
		gtk_button_set_icon_name(GTK_BUTTON(cnnwin->priv->pin_button), "org.remmina.Remmina-pin-up-symbolic");
}

static void rcw_toolbar_pin(GtkWidget *widget, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	remmina_pref.toolbar_pin_down = cnnwin->priv->pin_down = !cnnwin->priv->pin_down;
	remmina_pref_save();
	rcw_update_pin(cnnwin);
}

static void rco_disconnect_current_page(RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);

	/* Disconnects the connection which is currently in view in the notebook */
	remmina_protocol_widget_close_connection(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));
}

static void rcw_kp_ungrab(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	if (cnnwin->priv->grab_retry_eventsourceid) {
		g_source_remove(cnnwin->priv->grab_retry_eventsourceid);
		cnnwin->priv->grab_retry_eventsourceid = 0;
	}
	if (cnnwin->priv->delayed_grab_eventsourceid) {
		g_source_remove(cnnwin->priv->delayed_grab_eventsourceid);
		cnnwin->priv->delayed_grab_eventsourceid = 0;
	}
	if (cnnwin->priv->grab_realize_source_id) {
		g_source_remove(cnnwin->priv->grab_realize_source_id);
		cnnwin->priv->grab_realize_source_id = 0;
	}
	cnnwin->priv->grab_current_status = FALSE;
	cnnwin->priv->grab_pending_status = FALSE;

#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: --- ungrabbing");
#endif

	GtkNative *native = gtk_widget_get_native(GTK_WIDGET(cnnwin));
	if (native != NULL) {
		GdkSurface *surface = gtk_native_get_surface(native);
		if (GDK_IS_TOPLEVEL(surface)) {
			gdk_toplevel_restore_system_shortcuts(GDK_TOPLEVEL(surface));
		}
	}

	if (cnnwin->priv->multimon_areas != NULL) {
		for (guint i = 0; i < cnnwin->priv->multimon_areas->len; i++) {
			MultimonWindow *fswin = g_ptr_array_index(cnnwin->priv->multimon_areas, i);
			if (fswin != NULL && G_IS_OBJECT(fswin) && fswin->priv != NULL) {
				GtkNative *fs_native = gtk_widget_get_native(GTK_WIDGET(fswin));
				if (fs_native != NULL) {
					GdkSurface *fs_surface = gtk_native_get_surface(fs_native);
					if (GDK_IS_TOPLEVEL(fs_surface)) {
						gdk_toplevel_restore_system_shortcuts(GDK_TOPLEVEL(fs_surface));
					}
				}
			}
		}
	}

	if (cnnwin->priv->grab_retry_eventsourceid) {
		g_source_remove(cnnwin->priv->grab_retry_eventsourceid);
		cnnwin->priv->grab_retry_eventsourceid = 0;
	}
}

static void rcw_run_feature(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	RemminaProtocolFeature *feature;
	RemminaProtocolWidget* proto;

	if(data == NULL){
		return;
	}

	feature = (RemminaProtocolFeature *)g_object_get_data(G_OBJECT(action), "feature-type");
	proto = (RemminaProtocolWidget *)g_object_get_data(G_OBJECT(action), "proto");
	remmina_protocol_widget_call_feature_by_ref(proto, feature);
}

static void rcw_handle_keystrokes(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	gchar* keystrokes;

	if(data == NULL){
		return;
	}

	keystrokes = (gchar*)g_object_get_data(G_OBJECT(action), "keystrokes");
	remmina_protocol_widget_send_keystrokes(REMMINA_PROTOCOL_WIDGET(data), keystrokes);
}


void rcw_grab_notification_check(GObject* self, GParamSpec* pspec, gpointer user_data)
{
	RemminaConnectionWindow *cnnwin = (RemminaConnectionWindow *)user_data;

	if (strcmp(g_param_spec_get_name(pspec), "shortcuts-inhibited") == 0) {
		g_object_get(GDK_TOPLEVEL(self), "shortcuts-inhibited", &(cnnwin->priv->grab_current_status), NULL);
	}
}

static void rcw_keyboard_grab(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	GtkWindow *active_win = GTK_WINDOW(cnnwin);
	if (!gtk_window_is_active(active_win) && cnnwin->priv->multimon_areas != NULL) {
		for (guint i = 0; i < cnnwin->priv->multimon_areas->len; i++) {
			MultimonWindow *fswin = g_ptr_array_index(cnnwin->priv->multimon_areas, i);
			if (fswin != NULL && G_IS_OBJECT(fswin) && fswin->priv != NULL &&
			    gtk_window_is_active(GTK_WINDOW(fswin))) {
				active_win = GTK_WINDOW(fswin);
				break;
			}
		}
	}

	GtkNative *native = gtk_widget_get_native(GTK_WIDGET(active_win));
	if (native != NULL) {
		GdkSurface *surface = gtk_native_get_surface(native);
		if (GDK_IS_TOPLEVEL(surface)) {
			g_signal_connect(G_OBJECT(surface), "notify", G_CALLBACK(rcw_grab_notification_check), cnnwin);
			gdk_toplevel_inhibit_system_shortcuts(GDK_TOPLEVEL(surface), NULL);
		}
	}
}

static gboolean rcw_keyboard_grab_realize(RemminaConnectionObject *cnnobj)
{
#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING");
#endif
	cnnobj->cnnwin->priv->grab_realize_source_id = 0;
	if (!cnnobj->cnnwin->priv->grab_pending_status) {
#if DEBUG_KB_GRABBING
		REMMINA_DEBUG("DEBUG_KB_GRABBING: ungrabing");
#endif
		rcw_kp_ungrab(cnnobj->cnnwin);
		cnnobj->cnnwin->priv->grab_current_status = FALSE;
		return G_SOURCE_REMOVE;
	}

	if (!gtk_window_is_active(GTK_WINDOW(cnnobj->cnnwin)) && !rcw_is_any_multimon_window_active(cnnobj->cnnwin)) {
#if DEBUG_KB_GRABBING
		REMMINA_DEBUG("DEBUG_KB_GRABBING: canceled, no connection window is active for now");
#endif
		return G_SOURCE_REMOVE;
	}
#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: call grab");
#endif
	rcw_keyboard_grab(cnnobj->cnnwin);
	cnnobj->cnnwin->priv->grab_current_status = TRUE;
	return G_SOURCE_REMOVE;
}

static void rcw_keyboard_grab_request(RemminaConnectionObject *cnnobj, gboolean want_grab)
{
	if (!cnnobj || cnnobj->connected == FALSE) {
		return;
	}

	// option must be activated grab
	if (want_grab && remmina_file_get_int(cnnobj->remmina_file, "keyboard_grab", FALSE) == FALSE) {
		return;
	}

#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: grab_wanted=%d, done=%d", want_grab, cnnobj->cnnwin->priv->grab_current_status);
#endif

	gboolean changed = cnnobj->cnnwin->priv->grab_pending_status != want_grab || cnnobj->cnnwin->priv->grab_pending_status != cnnobj->cnnwin->priv->grab_current_status;
	if (changed && cnnobj->cnnwin->priv->grab_realize_source_id != 0 && !want_grab) {
#if DEBUG_KB_GRABBING
		REMMINA_DEBUG("DEBUG_KB_GRABBING: ignoring ungrab because grab already asked in this session");
#endif
		return;
	}
	cnnobj->cnnwin->priv->grab_pending_status = want_grab;

	if (changed && cnnobj->cnnwin->priv->grab_realize_source_id == 0) {
#if DEBUG_KB_GRABBING
		REMMINA_DEBUG("DEBUG_KB_GRABBING: launch deferred realize");
#endif
		cnnobj->cnnwin->priv->grab_realize_source_id = g_timeout_add(200, (GSourceFunc)rcw_keyboard_grab_realize, cnnobj);
	}
}

static void rcw_close_all_connections(RemminaConnectionWindow *cnnwin)
{
	RemminaConnectionWindowPriv *priv = cnnwin->priv;
	GtkNotebook *notebook;
	GtkWidget *w;
	RemminaConnectionObject *cnnobj;
	gint i, n;

	/* connection already closed */
	if (!priv)
		return;

	notebook = GTK_NOTEBOOK(priv->notebook);

	if (GTK_IS_WIDGET(notebook)) {
		n = gtk_notebook_get_n_pages(notebook);
		for (i = n - 1; i >= 0; i--) {
			w = gtk_notebook_get_nth_page(notebook, i);
			GList *list = g_object_get_data(G_OBJECT(w), "cnnobj-list");
			if (list) {
				GList *copy = g_list_copy(list);
				for (GList *l = copy; l != NULL; l = l->next) {
					RemminaConnectionObject *co = (RemminaConnectionObject *)l->data;
					if (co && co->proto){
						remmina_protocol_widget_close_connection(REMMINA_PROTOCOL_WIDGET(co->proto));
					}
				}
				g_list_free(copy);
			} else {
				cnnobj = (RemminaConnectionObject *)g_object_get_data(G_OBJECT(w), "cnnobj");
				if (cnnobj && cnnobj->proto){
					remmina_protocol_widget_close_connection(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));
				}
			}
		}
	}
}

void rcw_delete_response(GObject *gobject, GAsyncResult *result, gpointer user_data){
	GError *err = NULL;
	int button = gtk_alert_dialog_choose_finish (GTK_ALERT_DIALOG(gobject), result, &err);
	if (err){
		g_error_free(err);
		return;
	}
	if (button == 1){
		rcw_close_all_connections(user_data);
	}
}

gboolean rcw_delete(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	if (!REMMINA_IS_CONNECTION_WINDOW(cnnwin)) {
		return TRUE;
	}

	RemminaConnectionWindowPriv *priv = cnnwin->priv;
	/* connection already closed */
	if (!priv) {
		return TRUE;
	}

	GtkNotebook *notebook = GTK_NOTEBOOK(priv->notebook);
	GtkAlertDialog *dialog;
	GtkWidget *w;
	gint i, n, nopen;

	if (cnnwin->priv->on_delete_confirm_mode != RCW_ONDELETE_NOCONFIRM) {
		n = gtk_notebook_get_n_pages(notebook);
		nopen = 0;
		/* count all non-closed connections */
		for(i = 0; i < n; i ++) {
			w = gtk_notebook_get_nth_page(notebook, i);
			GList *list = g_object_get_data(G_OBJECT(w), "cnnobj-list");
			if (list) {
				for (GList *l = list; l != NULL; l = l->next) {
					RemminaConnectionObject *co = (RemminaConnectionObject *)l->data;
					if (co && co->proto && !remmina_protocol_widget_is_closed((RemminaProtocolWidget *)co->proto)){
						nopen ++;
					}
				}
			} else {
				RemminaConnectionObject *cnnobj = rcw_get_cnnobj_at_page(cnnwin, i);
				if (cnnobj && cnnobj->proto && !remmina_protocol_widget_is_closed((RemminaProtocolWidget *)cnnobj->proto)){
					nopen ++;
				}
			}
		}
		if (nopen > 1) {
			if (remmina_pref.confirm_close) {
				dialog = gtk_alert_dialog_new(_("Are you sure you want to close %i active connections in the current window?"), nopen);
				gtk_alert_dialog_set_modal(dialog, TRUE);
				const char* buttons[] = {_("Cancel"), _("Proceed"), NULL};
				gtk_alert_dialog_set_buttons(dialog, buttons);
				gtk_alert_dialog_set_cancel_button (dialog, 0); 
				gtk_alert_dialog_set_default_button (dialog, 1); 
				gtk_alert_dialog_choose(dialog, GTK_WINDOW(cnnwin), NULL, rcw_delete_response, cnnwin);
				g_object_unref(dialog);
			}
			else {
				rcw_close_all_connections(cnnwin);
			}
		}
		else if (nopen == 1) {
			if (remmina_pref.confirm_close) {
				dialog = gtk_alert_dialog_new(_("Are you sure you want to close this last active connection?"));
				gtk_alert_dialog_set_modal(dialog, TRUE);
				const char* buttons[] = {_("Cancel"), _("Proceed"), NULL};
				gtk_alert_dialog_set_buttons(dialog, buttons);
				gtk_alert_dialog_set_cancel_button (dialog, 0); 
				gtk_alert_dialog_set_default_button (dialog, 1); 
				gtk_alert_dialog_choose(dialog, GTK_WINDOW(cnnwin), NULL, rcw_delete_response, cnnwin);
				g_object_unref(dialog);
			}
			else {
				rcw_close_all_connections(cnnwin);
			}
		}
		else {
			rcw_close_all_connections(cnnwin);
		}
	}
	else {
		rcw_close_all_connections(cnnwin);
	}
	

	return TRUE;
}

static gboolean rcw_delete_event(GtkWidget *widget, GdkEvent *event, gpointer data)
{
	TRACE_CALL(__func__);
	rcw_delete(RCW(widget));
	return TRUE;
}

static void rcw_destroy(GtkWidget *widget, gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv;
	RemminaConnectionWindow *cnnwin;

	if (!REMMINA_IS_CONNECTION_WINDOW(widget))
		return;

	cnnwin = (RemminaConnectionWindow *)widget;
	priv = cnnwin->priv;

	rcw_kp_ungrab(cnnwin);

	if (priv->acs_eventsourceid) {
		g_source_remove(priv->acs_eventsourceid);
		priv->acs_eventsourceid = 0;
	}
	if (priv->spf_eventsourceid) {
		g_source_remove(priv->spf_eventsourceid);
		priv->spf_eventsourceid = 0;
	}
	if (priv->grab_retry_eventsourceid) {
		g_source_remove(priv->grab_retry_eventsourceid);
		priv->grab_retry_eventsourceid = 0;
	}
	if (priv->grab_realize_source_id) {
		g_source_remove(priv->grab_realize_source_id);
		priv->grab_realize_source_id = 0;
	}
	if (cnnwin->priv->delayed_grab_eventsourceid) {
		g_source_remove(cnnwin->priv->delayed_grab_eventsourceid);
		cnnwin->priv->delayed_grab_eventsourceid = 0;
	}
	if (priv->ftb_show_eventsource) {
		g_source_remove(priv->ftb_show_eventsource);
		priv->ftb_show_eventsource = 0;
	}
	if (priv->ftb_hide_eventsource) {
		g_source_remove(priv->ftb_hide_eventsource);
		priv->ftb_hide_eventsource = 0;
	}
	if (priv->ftb_show_eventsource) {
		g_source_remove(priv->ftb_show_eventsource);
		priv->ftb_show_eventsource = 0;
	}
	if (priv->tar_eventsource) {
		g_source_remove(priv->tar_eventsource);
		priv->tar_eventsource = 0;
	}
	if (priv->hidetb_eventsource) {
		g_source_remove(priv->hidetb_eventsource);
		priv->hidetb_eventsource = 0;
	}
	if (priv->dwp_eventsourceid) {
		g_source_remove(priv->dwp_eventsourceid);
		priv->dwp_eventsourceid = 0;
	}
	rcw_dispose_widget_areas(priv);

	/* There is no need to destroy priv->floating_toolbar_widget,
	 * because it’s our child and will be destroyed automatically */

	cnnwin->priv = NULL;
	g_free(priv);
}

static gboolean rcw_notify_widget_toolbar_placement(GtkWidget *widget, gpointer data)
{
	TRACE_CALL(__func__);
	GType rcwtype;

	rcwtype = rcw_get_type();
	if (G_TYPE_CHECK_INSTANCE_TYPE(widget, rcwtype)) {
		g_signal_emit_by_name(G_OBJECT(widget), "toolbar-place");
		return TRUE;
	}
	return FALSE;
}


static gboolean rcw_drop(GtkDropTarget *target, const GValue  *value, double x, double y, gpointer user_data)
{
	TRACE_CALL(__func__);
	gint new_toolbar_placement;
	GtkWidget* widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target));
	gint wa_width = gtk_widget_get_width(widget);
	gint wa_height = gtk_widget_get_height(widget);

	if (wa_width * y >= wa_height * x) {
		if (wa_width * y > wa_height * (wa_width - x)) {
			new_toolbar_placement = TOOLBAR_PLACEMENT_BOTTOM;
		} else {
			new_toolbar_placement = TOOLBAR_PLACEMENT_LEFT;
		}
	} else {
		if (wa_width * y > wa_height * (wa_width - x)) {
			new_toolbar_placement = TOOLBAR_PLACEMENT_RIGHT;
		} else {
			new_toolbar_placement = TOOLBAR_PLACEMENT_TOP;
		}
	}


	if (new_toolbar_placement != remmina_pref.toolbar_placement) {
		/* Save new position */
		remmina_pref.toolbar_placement = new_toolbar_placement;
		remmina_pref_save();

		/* Signal all windows that the toolbar must be moved */
		remmina_widget_pool_foreach(rcw_notify_widget_toolbar_placement, NULL);
	}


	return TRUE;
}


static void rcw_update_toolbar_opacity(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnwin->priv;
	RemminaConnectionObject *cnnobj;

	cnnobj = rcw_get_visible_cnnobj(cnnwin);
	if (!cnnobj) return;

	priv->floating_toolbar_opacity = (1.0 - TOOLBAR_OPACITY_MIN) / ((gdouble)TOOLBAR_OPACITY_LEVEL)
					 * ((gdouble)(TOOLBAR_OPACITY_LEVEL - remmina_file_get_int(cnnobj->remmina_file, "toolbar_opacity", 0)))
					 + TOOLBAR_OPACITY_MIN;
	if (priv->floating_toolbar_widget)
		gtk_widget_set_opacity(GTK_WIDGET(priv->overlay_ftb_overlay), priv->floating_toolbar_opacity);
}

static gboolean rcw_floating_toolbar_make_invisible(gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = (RemminaConnectionWindowPriv *)data;

	gtk_widget_set_opacity(GTK_WIDGET(priv->overlay_ftb_overlay), 0.0);
	priv->ftb_hide_eventsource = 0;
	return G_SOURCE_REMOVE;
}

static void rcw_floating_toolbar_show(RemminaConnectionWindow *cnnwin, gboolean show)
{
	TRACE_CALL(__func__);
	if (!cnnwin || !cnnwin->priv) {
		return;
	}
	RemminaConnectionWindowPriv *priv = cnnwin->priv;

	if (priv->floating_toolbar_widget == NULL) {
		return;
	}

	if (show || priv->pin_down) {
		if (priv->ftb_show_eventsource) {
			g_source_remove(priv->ftb_show_eventsource);
			priv->ftb_show_eventsource = 0;
		}
		/* Make the FTB no longer transparent, in case we have an hidden toolbar */
		rcw_update_toolbar_opacity(cnnwin);
		/* Remove outstanding hide events, if not yet active */
		if (priv->ftb_hide_eventsource) {
			g_source_remove(priv->ftb_hide_eventsource);
			priv->ftb_hide_eventsource = 0;
		}
	} else {
		/* If we are hiding and the toolbar must be made invisible, schedule
		 * a later toolbar hide */
		if (remmina_pref.fullscreen_toolbar_visibility == FLOATING_TOOLBAR_VISIBILITY_INVISIBLE)
			if (priv->ftb_hide_eventsource == 0)
				priv->ftb_hide_eventsource = g_timeout_add(1000, rcw_floating_toolbar_make_invisible, priv);
	}

	gtk_revealer_set_reveal_child(GTK_REVEALER(priv->revealer), show || priv->pin_down);
}

static void rco_get_desktop_size(RemminaConnectionObject *cnnobj, gint *width, gint *height)
{
	TRACE_CALL(__func__);
	RemminaProtocolWidget *gp = REMMINA_PROTOCOL_WIDGET(cnnobj->proto);


	*width = remmina_protocol_widget_get_width(gp);
	*height = remmina_protocol_widget_get_height(gp);
	if (*width == 0) {
		/* Before connecting we do not have real remote width/height,
		 * so we ask profile values */
		*width = remmina_protocol_widget_get_profile_remote_width(gp);
		*height = remmina_protocol_widget_get_profile_remote_height(gp);
	}
}

static void rco_set_scrolled_policy(RemminaScaleMode scalemode, GtkScrolledWindow *scrolled_window)
{
	TRACE_CALL(__func__);

	gtk_scrolled_window_set_policy(scrolled_window,
				       scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED ? GTK_POLICY_NEVER : GTK_POLICY_AUTOMATIC,
				       scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED ? GTK_POLICY_NEVER : GTK_POLICY_AUTOMATIC);
}

static GtkWidget *rco_create_scrolled_container(RemminaScaleMode scalemode, int view_mode)
{
	GtkWidget *scrolled_container;

	if (view_mode == VIEWPORT_FULLSCREEN_MODE) {
		scrolled_container = remmina_scrolled_viewport_new();
	} else {
		scrolled_container = gtk_scrolled_window_new();
		rco_set_scrolled_policy(scalemode, GTK_SCROLLED_WINDOW(scrolled_container));
		//gtk_container_set_border_width(GTK_CONTAINER(scrolled_container), 0);
		gtk_widget_set_vexpand(scrolled_container, TRUE);
		gtk_widget_set_hexpand(scrolled_container, TRUE);
		gtk_widget_set_focusable(scrolled_container, FALSE);
	}

	gtk_widget_set_name(scrolled_container, "remmina-scrolled-container");

	return scrolled_container;
}

static gboolean rcw_toolbar_autofit_restore(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	RemminaConnectionWindowPriv *priv = cnnwin->priv;
	RemminaConnectionObject *cnnobj;
	gint dwidth, dheight;

	cnnwin->priv->tar_eventsource = 0;

	if (priv->toolbar_is_reconfiguring){
		return G_SOURCE_REMOVE;
	}
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return FALSE;

	if (cnnobj->connected && GTK_IS_SCROLLED_WINDOW(cnnobj->scrolled_container)) {
		rco_get_desktop_size(cnnobj, &dwidth, &dheight);
		gint nba_width = gtk_widget_get_width(GTK_WIDGET(priv->notebook));
		gint nba_height = gtk_widget_get_height(GTK_WIDGET(priv->notebook));
		gint ca_width = gtk_widget_get_width(cnnobj->scrolled_container);
		gint ca_height = gtk_widget_get_height(cnnobj->scrolled_container);
		gint ta_width = gtk_widget_get_width(priv->toolbar);
		gint ta_height = gtk_widget_get_height(priv->toolbar);
		if (remmina_pref.toolbar_placement == TOOLBAR_PLACEMENT_LEFT ||
		    remmina_pref.toolbar_placement == TOOLBAR_PLACEMENT_RIGHT){
			gtk_window_set_default_size(GTK_WINDOW(cnnobj->cnnwin), MAX(1, dwidth + ta_width + nba_width - ca_width),
					  MAX(1, dheight + nba_height - ca_height));
		}
		else{
			gtk_window_unmaximize(GTK_WINDOW(cnnobj->cnnwin));
			gtk_window_set_default_size(GTK_WINDOW(cnnobj->cnnwin), MAX(1, dwidth + nba_width - ca_width),
					  MAX(1, dheight + ta_height + nba_height - ca_height));
		}
	}
	if (GTK_IS_SCROLLED_WINDOW(cnnobj->scrolled_container)) {
		RemminaScaleMode scalemode = get_current_allowed_scale_mode(cnnobj, NULL, NULL);
		rco_set_scrolled_policy(scalemode, GTK_SCROLLED_WINDOW(cnnobj->scrolled_container));
	}

	return G_SOURCE_REMOVE;
}

static void rcw_toolbar_autofit(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;
	if (cnnwin->priv->toolbar_is_reconfiguring){
		return;
	}
		
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) {
		return;
	}

	if (GTK_IS_SCROLLED_WINDOW(cnnobj->scrolled_container)) {
			gtk_window_unfullscreen(GTK_WINDOW(cnnwin)); 
		if (gtk_window_is_fullscreen(GTK_WINDOW(cnnwin))){
			gtk_window_unfullscreen(GTK_WINDOW(cnnwin)); 
		}

		/* It’s tricky to make the toolbars disappear automatically, while keeping scrollable.
		 * Please tell me if you know a better way to do this */
		gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(cnnobj->scrolled_container), GTK_POLICY_NEVER, GTK_POLICY_NEVER);

		cnnwin->priv->tar_eventsource = g_timeout_add(200, (GSourceFunc)rcw_toolbar_autofit_restore, cnnwin);
	}
}



void rco_get_monitor_geometry(RemminaConnectionObject *cnnobj, GdkRectangle *sz)
{
	TRACE_CALL(__func__);

	/* Fill sz with the monitor (or workarea) size and position
	 * of the monitor (or workarea) where cnnobj->cnnwin is located */

	GdkDisplay *display;
	GdkMonitor *monitor;

	sz->x = sz->y = sz->width = sz->height = 300;

	if (!cnnobj)
		return;
	if (!cnnobj->cnnwin)
		return;
	if (!gtk_widget_is_visible(GTK_WIDGET(cnnobj->cnnwin)))
		return;

	display = gtk_widget_get_display(GTK_WIDGET(cnnobj->cnnwin));
	GtkNative* native = gtk_widget_get_native((GTK_WIDGET(cnnobj->cnnwin)));
	GdkSurface *surface = gtk_native_get_surface(native);
	monitor = gdk_display_get_monitor_at_surface(display, surface);


	gdk_monitor_get_geometry(monitor, sz);

}

static void rco_check_resize(RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	gboolean scroll_required = FALSE;

	GdkRectangle monitor_geometry;
	gint rd_width, rd_height;
	gint scalemode;

	scalemode = remmina_protocol_widget_get_current_scale_mode(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));

	/* Get remote destkop size */
	rco_get_desktop_size(cnnobj, &rd_width, &rd_height);

	/* Get our monitor size */
	rco_get_monitor_geometry(cnnobj, &monitor_geometry);

	if (!remmina_protocol_widget_get_expand(REMMINA_PROTOCOL_WIDGET(cnnobj->proto)) &&
	    (monitor_geometry.width < rd_width || monitor_geometry.height < rd_height) &&
	    scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_NONE)
		scroll_required = TRUE;

	switch (cnnobj->cnnwin->priv->view_mode) {
	case SCROLLED_FULLSCREEN_MODE:
		gtk_window_set_default_size(GTK_WINDOW(cnnobj->cnnwin), monitor_geometry.width, monitor_geometry.height);
		gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(cnnobj->scrolled_container),
					       (scroll_required ? GTK_POLICY_AUTOMATIC : GTK_POLICY_NEVER),
					       (scroll_required ? GTK_POLICY_AUTOMATIC : GTK_POLICY_NEVER));
		break;

	case VIEWPORT_FULLSCREEN_MODE:
		gtk_window_set_default_size(GTK_WINDOW(cnnobj->cnnwin), monitor_geometry.width, monitor_geometry.height);


		break;

	case SCROLLED_WINDOW_MODE:
		if (remmina_file_get_int(cnnobj->remmina_file, "viewmode", UNDEFINED_MODE) == UNDEFINED_MODE) {
			/* ToDo: is this really needed ? When ? */
			gtk_window_set_default_size(GTK_WINDOW(cnnobj->cnnwin),
						    MIN(rd_width, monitor_geometry.width), MIN(rd_height, monitor_geometry.height));
			if (rd_width >= monitor_geometry.width || rd_height >= monitor_geometry.height) {
				gtk_window_maximize(GTK_WINDOW(cnnobj->cnnwin));
				remmina_file_set_int(cnnobj->remmina_file, "window_maximize", TRUE);
			} else {
				rcw_toolbar_autofit(NULL, cnnobj->cnnwin);
				remmina_file_set_int(cnnobj->remmina_file, "window_maximize", FALSE);
			}
		} else {
			if (remmina_file_get_int(cnnobj->remmina_file, "window_maximize", FALSE))
				gtk_window_maximize(GTK_WINDOW(cnnobj->cnnwin));
		}
		break;

	default:
		break;
	}
}

static void rcw_set_tooltip(GtkWidget *item, const gchar *tip, guint key1, guint key2)
{
	TRACE_CALL(__func__);
	gchar *s1;
	gchar *s2;

	if (remmina_pref.hostkey && key1) {
		if (key2)
			s1 = g_strdup_printf(" (%s + %s,%s)", gdk_keyval_name(remmina_pref.hostkey),
					     gdk_keyval_name(gdk_keyval_to_upper(key1)), gdk_keyval_name(gdk_keyval_to_upper(key2)));
		else if (key1 == remmina_pref.hostkey)
			s1 = g_strdup_printf(" (%s)", gdk_keyval_name(remmina_pref.hostkey));
		else
			s1 = g_strdup_printf(" (%s + %s)", gdk_keyval_name(remmina_pref.hostkey),
					     gdk_keyval_name(gdk_keyval_to_upper(key1)));
	} else {
		s1 = NULL;
	}
	s2 = g_strdup_printf("%s%s", tip, s1 ? s1 : "");
	gtk_widget_set_tooltip_text(item, s2);
	g_free(s2);
	g_free(s1);
}

static void remmina_protocol_widget_update_alignment(RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	RemminaScaleMode scalemode;
	gboolean scaledexpandedmode;
	int rdwidth, rdheight;
	gfloat aratio;

	if (!cnnobj->plugin_can_scale) {
		/* If we have a plugin that cannot scale,
		 * (i.e. SFTP plugin), then we expand proto */
		gtk_widget_set_halign(GTK_WIDGET(cnnobj->proto), GTK_ALIGN_FILL);
		gtk_widget_set_valign(GTK_WIDGET(cnnobj->proto), GTK_ALIGN_FILL);
	} else {
		/* Plugin can scale */

		scalemode = get_current_allowed_scale_mode(cnnobj, NULL, NULL);
		scaledexpandedmode = remmina_protocol_widget_get_expand(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));

		/* Check if we need aspectframe and create/destroy it accordingly */
		if (scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED && !scaledexpandedmode) {
			/* We need an aspectframe as a parent of proto */
			rdwidth = remmina_protocol_widget_get_width(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));
			rdheight = remmina_protocol_widget_get_height(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));
			aratio = (gfloat)rdwidth / (gfloat)rdheight;
			if (!cnnobj->aspectframe) {
				/* We need a new aspectframe */
				cnnobj->aspectframe = gtk_aspect_frame_new(0.5, 0.5, aratio, FALSE);
				gtk_widget_set_name(cnnobj->aspectframe, "remmina-cw-aspectframe");
				g_object_ref(cnnobj->proto);
				gtk_viewport_set_child(GTK_VIEWPORT(cnnobj->viewport), cnnobj->aspectframe);
				gtk_aspect_frame_set_child(GTK_ASPECT_FRAME(cnnobj->aspectframe), cnnobj->proto);
				g_object_unref(cnnobj->proto);
				if (cnnobj != NULL && cnnobj->cnnwin != NULL && cnnobj->cnnwin->priv->notebook != NULL)
					rcw_grab_focus(cnnobj->cnnwin);
			} else {
				gtk_aspect_frame_set_xalign(GTK_ASPECT_FRAME(cnnobj->aspectframe), 0.5);
				gtk_aspect_frame_set_yalign(GTK_ASPECT_FRAME(cnnobj->aspectframe), 0.5);
				gtk_aspect_frame_set_ratio(GTK_ASPECT_FRAME(cnnobj->aspectframe), aratio);
				gtk_aspect_frame_set_obey_child(GTK_ASPECT_FRAME(cnnobj->aspectframe), FALSE);
			}
		} else {
			/* We do not need an aspectframe as a parent of proto */
			if (cnnobj->aspectframe) {
				/* We must remove the old aspectframe reparenting proto to viewport */
				g_object_ref(cnnobj->aspectframe);
				g_object_ref(cnnobj->proto);
				gtk_aspect_frame_set_child(GTK_ASPECT_FRAME(cnnobj->aspectframe), NULL);
				gtk_viewport_set_child(GTK_VIEWPORT(cnnobj->viewport), NULL);
				g_object_unref(cnnobj->aspectframe);
				cnnobj->aspectframe = NULL;
				gtk_viewport_set_child(GTK_VIEWPORT(cnnobj->viewport), cnnobj->proto);
				g_object_unref(cnnobj->proto);
				if (cnnobj != NULL && cnnobj->cnnwin != NULL && cnnobj->cnnwin->priv->notebook != NULL)
					rcw_grab_focus(cnnobj->cnnwin);
			}
		}

		if (scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED || scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_DYNRES) {
			/* We have a plugin that can be scaled, and the scale button
			 * has been pressed. Give it the correct WxH maintaining aspect
			 * ratio of remote destkop size */
			gtk_widget_set_halign(GTK_WIDGET(cnnobj->proto), GTK_ALIGN_FILL);
			gtk_widget_set_valign(GTK_WIDGET(cnnobj->proto), GTK_ALIGN_FILL);
		} else {
			/* Plugin can scale, but no scaling is active. Ensure that we have
			 * aspectframe with a ratio of 1 */
			gtk_widget_set_halign(GTK_WIDGET(cnnobj->proto), GTK_ALIGN_CENTER);
			gtk_widget_set_valign(GTK_WIDGET(cnnobj->proto), GTK_ALIGN_CENTER);
		}
	}
}

static void nb_set_current_page(GtkNotebook *notebook, GtkWidget *page)
{
	gint np, i;

	np = gtk_notebook_get_n_pages(notebook);
	for (i = 0; i < np; i++) {
		if (gtk_notebook_get_nth_page(notebook, i) == page) {
			gtk_notebook_set_current_page(notebook, i);
			break;
		}
	}
}

static void nb_migrate_message_panels(GtkWidget *frompage, GtkWidget *topage)
{
	// Migrate RemminaMessagePanel children from one notebook page to another.
	// GTK4: iterate the widget tree directly instead of gtk_container_get_children.
	GtkWidget *child = gtk_widget_get_first_child(frompage);
	while (child != NULL) {
		GtkWidget *next = gtk_widget_get_next_sibling(child);
		if (REMMINA_IS_MESSAGE_PANEL(child)) {
			g_object_ref(child);
			gtk_box_remove(GTK_BOX(frompage), child);
			gtk_box_prepend(GTK_BOX(topage), child);
			g_object_unref(child);
		}
		child = next;
	}
}

static void rcw_migrate(RemminaConnectionWindow *from, RemminaConnectionWindow *to)
{
	/* Migrate a complete notebook from a window to another */

	gchar *tag;
	gint cp, np, i;
	GtkNotebook *from_notebook;
	GtkWidget *frompage, *newpage, *old_scrolled_container;
	RemminaConnectionObject *cnnobj;
	RemminaScaleMode scalemode;

	/* Migrate TAG */
	tag = g_strdup((gchar *)g_object_get_data(G_OBJECT(from), "tag"));
	g_object_set_data_full(G_OBJECT(to), "tag", tag, (GDestroyNotify)g_free);

	/* Migrate notebook content */
	from_notebook = from->priv->notebook;
	if (from_notebook && GTK_IS_NOTEBOOK(from_notebook)) {

		cp = gtk_notebook_get_current_page(from_notebook);
		np = gtk_notebook_get_n_pages(from_notebook);
		/* Create pages on dest notebook and migrate
		 * page content */
		for (i = 0; i < np; i++) {
			frompage = gtk_notebook_get_nth_page(from_notebook, i);
			cnnobj = g_object_get_data(G_OBJECT(frompage), "cnnobj");

			/* Migrate actions */
			gtk_widget_insert_action_group(GTK_WIDGET(to), "rcw", G_ACTION_GROUP(cnnobj->action_group));

			/* A scrolled container must be recreated, because it can be different on the new window/page
			  depending on view_mode */
			scalemode = get_current_allowed_scale_mode(cnnobj, NULL, NULL);
			old_scrolled_container = cnnobj->scrolled_container;
			cnnobj->scrolled_container = rco_create_scrolled_container(scalemode, to->priv->view_mode);

			newpage = rcw_append_new_page(to, cnnobj);

			nb_migrate_message_panels(frompage, newpage);

			// Reparent the viewport (which is inside scrolled_container) to the new page
			g_object_ref(cnnobj->viewport);
			if (old_scrolled_container != NULL) {
				if (GTK_IS_SCROLLED_WINDOW(old_scrolled_container)) {
					gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(old_scrolled_container), NULL);
				} else if (GTK_IS_BOX(old_scrolled_container)) {
					gtk_box_remove(GTK_BOX(old_scrolled_container), cnnobj->viewport);
				} else {
					GtkWidget *parent = gtk_widget_get_parent(cnnobj->viewport);
					if (parent != NULL) {
						gtk_widget_unparent(cnnobj->viewport);
					}
				}
			} else {
				GtkWidget *parent = gtk_widget_get_parent(cnnobj->viewport);
				if (parent != NULL) {
					gtk_widget_unparent(cnnobj->viewport);
				}
			}

			if (GTK_IS_SCROLLED_WINDOW(cnnobj->scrolled_container)) {
				gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(cnnobj->scrolled_container), cnnobj->viewport);
			} else if (GTK_IS_BOX(cnnobj->scrolled_container)) {
				gtk_box_append(GTK_BOX(cnnobj->scrolled_container), cnnobj->viewport);
			}
			g_object_unref(cnnobj->viewport);

			if (old_scrolled_container != NULL && gtk_widget_get_parent(old_scrolled_container) == frompage) {
				gtk_box_remove(GTK_BOX(frompage), old_scrolled_container);
			}
		}

		/* Remove all the pages from source notebook */
		for (i = np - 1; i >= 0; i--){
			gtk_notebook_remove_page(from_notebook, i);
		}
		gtk_notebook_set_current_page(to->priv->notebook, cp);

	}
}

static void rcw_switch_viewmode(RemminaConnectionWindow *cnnwin, int newmode)
{
	gboolean is_maximized;
	RemminaConnectionWindow *newwin;
	gint old_width, old_height;
	int old_mode;

	old_mode = cnnwin->priv->view_mode;
	if (old_mode == newmode)
		return;

	if (newmode == VIEWPORT_FULLSCREEN_MODE || newmode == SCROLLED_FULLSCREEN_MODE) {
		if (old_mode == SCROLLED_WINDOW_MODE) {
			/* We are leaving SCROLLED_WINDOW_MODE, save W,H, and maximized
			 * status before self destruction of cnnwin */
			gtk_window_get_default_size(GTK_WINDOW(cnnwin), &old_width, &old_height);
			is_maximized = gtk_window_is_maximized(GTK_WINDOW(cnnwin));
		}
		newwin = rcw_create_fullscreen(GTK_WINDOW(cnnwin), cnnwin->priv->fss_view_mode);
		rcw_migrate(cnnwin, newwin);
		RemminaConnectionObject *cnnobj = rcw_get_visible_cnnobj(newwin);
		if (cnnobj && remmina_protocol_widget_get_multimon(REMMINA_PROTOCOL_WIDGET(cnnobj->proto)) >= 1) {
			newwin->priv->multi_mon = TRUE;
			rcw_create_widget_areas(cnnobj);
			rcw_show_widget_areas(newwin);
			if (cnnobj->connected) {
				rco_change_scalemode(cnnobj, TRUE, FALSE);
			}
			remmina_protocol_widget_call_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
					REMMINA_PROTOCOL_FEATURE_TYPE_MULTIMON, 0);
		}
		if (cnnobj) {
			rco_update_toolbar(cnnobj);
		}
		gtk_window_present(GTK_WINDOW(newwin));
		GtkWindowGroup *wingrp = gtk_window_group_new();
		gtk_window_group_add_window(wingrp, GTK_WINDOW(newwin));
		gtk_window_set_transient_for(GTK_WINDOW(newwin), NULL);

		if (old_mode == SCROLLED_WINDOW_MODE) {
			newwin->priv->ss_maximized = is_maximized;
			newwin->priv->ss_width = old_width;
			newwin->priv->ss_height = old_height;
		}
	} else {
		newwin = rcw_create_scrolled(cnnwin->priv->ss_width, cnnwin->priv->ss_height,
					     cnnwin->priv->ss_maximized);
		rcw_migrate(cnnwin, newwin);
		gtk_window_present(GTK_WINDOW(newwin));
		if (old_mode == VIEWPORT_FULLSCREEN_MODE || old_mode == SCROLLED_FULLSCREEN_MODE) {
			// We are leaving a FULLSCREEN mode, save some parameters
			// status before self destruction of cnnwin
			newwin->priv->fss_view_mode = old_mode;
		}
	}

	/* Prevent unreleased hostkey from old window to be released here */
	newwin->priv->hostkey_used = TRUE;
}


static void rcw_toolbar_fullscreen(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	RemminaConnectionObject *cnnobj;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	RemminaProtocolWidget *gp = REMMINA_PROTOCOL_WIDGET(cnnobj->proto);

	if (remmina_protocol_widget_get_multimon(gp) >= 1) {
		REMMINA_DEBUG("Fullscreen on all monitor");
	} else {
		REMMINA_DEBUG("Fullscreen on one monitor");
	}

	if ((toggle != NULL && toggle == GTK_WIDGET(cnnwin->priv->toolitem_fullscreen))) {
		if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle))) {
			if (remmina_protocol_widget_get_multimon(gp) >= 1){
				gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cnnwin->priv->toolitem_multimon), TRUE);
				cnnwin->priv->multi_mon = TRUE;
			}
			rcw_switch_viewmode(cnnwin, cnnwin->priv->fss_view_mode);
		} else {
			rcw_switch_viewmode(cnnwin, SCROLLED_WINDOW_MODE);
			remmina_file_set_int(cnnobj->remmina_file, "multimon", 0);
			remmina_file_save(cnnobj->remmina_file);
		}
	} else
	if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(cnnwin->priv->toolitem_multimon))) {
		rcw_switch_viewmode(cnnwin, cnnwin->priv->fss_view_mode);
	} else {
		rcw_switch_viewmode(cnnwin, SCROLLED_WINDOW_MODE);
	}
}

static void rco_viewport_fullscreen_mode(RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindow *newwin;

	cnnobj->cnnwin->priv->fss_view_mode = VIEWPORT_FULLSCREEN_MODE;
	newwin = rcw_create_fullscreen(GTK_WINDOW(cnnobj->cnnwin), VIEWPORT_FULLSCREEN_MODE);
	rcw_migrate(cnnobj->cnnwin, newwin);
	if (cnnobj && remmina_protocol_widget_get_multimon(REMMINA_PROTOCOL_WIDGET(cnnobj->proto)) >= 1) {
		newwin->priv->multi_mon = TRUE;
		rcw_create_widget_areas(cnnobj);
		rcw_show_widget_areas(newwin);
		if (cnnobj->connected) {
			rco_change_scalemode(cnnobj, TRUE, FALSE);
		}
		remmina_protocol_widget_call_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
				REMMINA_PROTOCOL_FEATURE_TYPE_MULTIMON, 0);
	}
	if (cnnobj) {
		rco_update_toolbar(cnnobj);
	}
	gtk_window_present(GTK_WINDOW(newwin));
	GtkWindowGroup *wingrp = gtk_window_group_new();
	gtk_window_group_add_window(wingrp, GTK_WINDOW(newwin));
	gtk_window_set_transient_for(GTK_WINDOW(newwin), NULL);
}

static void rco_scrolled_fullscreen_mode(RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindow *newwin;

	cnnobj->cnnwin->priv->fss_view_mode = SCROLLED_FULLSCREEN_MODE;
	newwin = rcw_create_fullscreen(GTK_WINDOW(cnnobj->cnnwin), SCROLLED_FULLSCREEN_MODE);
	rcw_migrate(cnnobj->cnnwin, newwin);
	if (cnnobj && remmina_protocol_widget_get_multimon(REMMINA_PROTOCOL_WIDGET(cnnobj->proto)) >= 1) {
		newwin->priv->multi_mon = TRUE;
		rcw_create_widget_areas(cnnobj);
		rcw_show_widget_areas(newwin);
		if (cnnobj->connected) {
			rco_change_scalemode(cnnobj, TRUE, FALSE);
		}
		remmina_protocol_widget_call_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
				REMMINA_PROTOCOL_FEATURE_TYPE_MULTIMON, 0);
	}
	if (cnnobj) {
		rco_update_toolbar(cnnobj);
	}
	gtk_window_present(GTK_WINDOW(newwin));
	GtkWindowGroup *wingrp = gtk_window_group_new();
	gtk_window_group_add_window(wingrp, GTK_WINDOW(newwin));
	gtk_window_set_transient_for(GTK_WINDOW(newwin), NULL);
}

static void rco_fullscreen_set(GSimpleAction* self, GVariant* parameter, gpointer user_data)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindow *cnnwin = (RemminaConnectionWindow*)user_data;
	RemminaConnectionObject* cnnobj = rcw_get_visible_cnnobj(cnnwin);

	if (strcmp(g_variant_get_string(parameter, NULL), "view")==0){
		rco_viewport_fullscreen_mode(cnnobj);
	}
	else {
		rco_scrolled_fullscreen_mode(cnnobj);
	}
}

static void rcw_leave_popdown( GtkPopover* self, gpointer data){
	TRACE_CALL(__func__);
	RemminaConnectionWindow* cnnwin = (RemminaConnectionWindow*)data;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;

	cnnwin->priv->in_popdown = FALSE;
}

static void rcw_button_popover_on_destroy(GtkWidget *button, gpointer user_data)
{
	GtkWidget *popover = GTK_WIDGET(g_object_get_data(G_OBJECT(button), "rcw-popover"));
	if (popover != NULL) {
		gtk_widget_unparent(popover);
		g_object_set_data(G_OBJECT(button), "rcw-popover", NULL);
	}
}

static void rcw_set_button_popover(GtkWidget *button, GtkPopoverMenu *popover_menu)
{
	GtkWidget *old_popover = GTK_WIDGET(g_object_get_data(G_OBJECT(button), "rcw-popover"));
	if (old_popover != NULL) {
		gtk_widget_unparent(old_popover);
	} else {
		g_signal_connect(G_OBJECT(button), "destroy", G_CALLBACK(rcw_button_popover_on_destroy), NULL);
	}
	gtk_widget_set_parent(GTK_WIDGET(popover_menu), button);
	g_object_set_data(G_OBJECT(button), "rcw-popover", popover_menu);
}

static void rcw_toolbar_fullscreen_option(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;
	GMenu *menu;
	GMenuItem *menuitem;
	GSimpleAction *action;
	GVariantType *vtype;
	GtkPopoverMenu* popover_menu;

	if (cnnwin->priv->toolbar_is_reconfiguring) {
		return;
	}

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) {
		return;
	}

	vtype = g_variant_type_new("s");
	cnnwin->priv->sticky = TRUE;

	menu = g_menu_new();
	GSimpleActionGroup* actions = g_simple_action_group_new();

	if (cnnwin->priv->view_mode == VIEWPORT_FULLSCREEN_MODE){
		action = g_simple_action_new_stateful ("scalar", vtype, g_variant_new_string ("view"));
	}
	else{
		action = g_simple_action_new_stateful ("scalar", vtype, g_variant_new_string ("scroll"));
	}
	g_signal_connect(action, "activate", G_CALLBACK(rco_fullscreen_set), cnnwin);
	g_action_map_add_action(G_ACTION_MAP(actions), G_ACTION(action));
	g_object_unref(action);
	gtk_widget_insert_action_group(GTK_WIDGET(cnnwin), "scalar", G_ACTION_GROUP(actions));
	g_object_unref(actions);

	menuitem = g_menu_item_new(_("Viewport Fullscreen mode"), "scalar.scalar::view");
	g_menu_append_item (menu, menuitem);
	g_object_unref(menuitem);

	menuitem = g_menu_item_new(("Scrolled Fullscreen mode"), "scalar.scalar::scroll");
	g_menu_append_item (menu, menuitem);
	g_object_unref(menuitem);

	popover_menu = (GtkPopoverMenu*)gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
	g_object_unref(menu);
	rcw_set_button_popover(toggle, popover_menu);
	gtk_popover_set_autohide(GTK_POPOVER(popover_menu), TRUE);
	cnnwin->priv->in_popdown = TRUE;
	g_signal_connect(popover_menu, "closed", G_CALLBACK(rcw_leave_popdown), cnnwin);
	gtk_popover_popup(GTK_POPOVER(popover_menu));

	g_variant_type_free (vtype);
}

static void rcw_scaler_expand(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;

	cnnobj = rcw_get_visible_cnnobj(cnnwin);
	if (!cnnobj)
		return;
	remmina_protocol_widget_set_expand(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), TRUE);
	remmina_file_set_int(cnnobj->remmina_file, "scaler_expand", TRUE);
	remmina_protocol_widget_update_alignment(cnnobj);
}

static void rcw_scaler_keep_aspect(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;

	cnnobj = rcw_get_visible_cnnobj(cnnwin);
	if (!cnnobj)
		return;

	remmina_protocol_widget_set_expand(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), FALSE);
	remmina_file_set_int(cnnobj->remmina_file, "scaler_expand", FALSE);
	remmina_protocol_widget_update_alignment(cnnobj);
}

static void rcw_scaler_set(GSimpleAction* self, GVariant* parameter, gpointer user_data){

	if (strcmp(g_variant_get_string(parameter, NULL), "keep")==0){
		rcw_scaler_keep_aspect(user_data);
	}
	else{
		rcw_scaler_expand(user_data);
	}

}

// create properly formatted action name based on menu label
static void rcw_create_action_names(gchar **name_out, gchar **str_out, const char *label, const char *group){
	gchar *name = g_strdup(label ? label : "");
	// replace invalid chars with _
	char *ptr = name;
	while (*ptr) {
		if (!g_ascii_isalnum(*ptr)) {
			*ptr = '_';
		}
		ptr++;
	}
	if (group == NULL || strcmp(group, "") == 0) {
		*str_out = g_strdup_printf("rcw.%s", name);
	} else {
		*str_out = g_strdup_printf("rcw.%s::%s", group, name);
	}
	*name_out = name;
}

static void rcw_toolbar_scaler_option(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv;
	RemminaConnectionObject *cnnobj;
	GMenu *menu;
	GMenuItem *menuitem;
	gboolean scaler_expand;
	GSimpleAction *action;
	GVariantType *vtype;
	GtkPopoverMenu* popover_menu;

	if (cnnwin->priv->toolbar_is_reconfiguring) {
		return;
	}

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) {
		return;
	}
	priv = cnnwin->priv;
	vtype = g_variant_type_new("s");

	scaler_expand = remmina_protocol_widget_get_expand(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));

	priv->sticky = TRUE;

	menu = g_menu_new();
	GSimpleActionGroup* actions = g_simple_action_group_new();
	if (!scaler_expand){
		action = g_simple_action_new_stateful ("scalar", vtype, g_variant_new_string ("keep"));
	}else{
		action = g_simple_action_new_stateful ("scalar", vtype, g_variant_new_string ("fill"));
	}
	g_signal_connect(action, "activate", G_CALLBACK(rcw_scaler_set), cnnwin);
	g_action_map_add_action(G_ACTION_MAP(actions), G_ACTION(action));
	g_object_unref(action);
	gtk_widget_insert_action_group(GTK_WIDGET(cnnwin), "scalar", G_ACTION_GROUP(actions));
	g_object_unref(actions);

	menuitem = g_menu_item_new(_("Keep aspect ratio when scaled"), "scalar.scalar::keep");
	g_menu_append_item (menu, menuitem);
	g_object_unref(menuitem);

	menuitem = g_menu_item_new(("Fill client window when scaled"), "scalar.scalar::fill");
	g_menu_append_item (menu, menuitem);
	g_object_unref(menuitem);

	popover_menu = (GtkPopoverMenu*)gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
	g_object_unref(menu);
	rcw_set_button_popover(toggle, popover_menu);
	gtk_popover_set_autohide(GTK_POPOVER(popover_menu), TRUE);
	cnnwin->priv->in_popdown = TRUE;
	g_signal_connect(popover_menu, "closed", G_CALLBACK(rcw_leave_popdown), cnnwin);
	gtk_popover_popup(GTK_POPOVER(popover_menu));

	g_variant_type_free (vtype);
}

static void rco_switch_page_activate(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	gint page_num;
	RemminaConnectionObject* cnnobj;
	

	if(data == NULL){
			return;
		}

	page_num = atoi(g_object_get_data(G_OBJECT(action), "new-page-num"));
	cnnobj = (RemminaConnectionObject *)g_object_get_data(G_OBJECT(action), "cnnobj");

	RemminaConnectionWindowPriv *priv = cnnobj->cnnwin->priv;
	gtk_notebook_set_current_page(GTK_NOTEBOOK(priv->notebook), page_num);

}

static void rcw_toolbar_switch_page_popdown(GtkWidget *widget, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnwin->priv;

	priv->sticky = FALSE;

	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_switch_page), FALSE);
	rcw_floating_toolbar_show(cnnwin, FALSE);
}

static void rcw_toolbar_switch_page(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	RemminaConnectionWindowPriv *priv = cnnwin->priv;
	RemminaConnectionObject *cnnobj, *cur_cnnobj;
	GtkPopoverMenu* popover_menu;
	GMenu *menu;
	gint i, n, cur;

	if (priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle)))
		return;

	priv->sticky = TRUE;

	menu = g_menu_new();
	cur = gtk_notebook_get_current_page(GTK_NOTEBOOK(priv->notebook));
	cur_cnnobj = rcw_get_cnnobj_at_page(cnnobj->cnnwin, cur);
	n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(priv->notebook));
	for (i = 0; i < n; i++) {
		cnnobj = rcw_get_cnnobj_at_page(cnnobj->cnnwin, i);
		
		gchar *name = NULL;
		gchar *detailed_action = NULL;
		const char* label_base = remmina_file_get_string(cnnobj->remmina_file, "name");
		gchar *label = g_strdup_printf("%s%s%i", label_base ? label_base : "", "switch", i);
		rcw_create_action_names(&name, &detailed_action, label, "");
		g_free(label);

		GSimpleAction *action = g_simple_action_new (name, NULL);
		GMenuItem* menuitem = g_menu_item_new(label_base, detailed_action);
		g_free(name);
		g_free(detailed_action);
		//save these to be accessed in callback 
		g_object_set_data(G_OBJECT(action), "cnnobj", (gpointer)cnnobj);
		g_object_set_data_full(G_OBJECT(action), "new-page-num", g_strdup_printf("%i", i), g_free);

		g_signal_connect (action, "activate", G_CALLBACK (rco_switch_page_activate), menuitem);
		g_action_map_add_action (G_ACTION_MAP (cur_cnnobj->action_group), G_ACTION (action));
		g_object_unref(action);

		g_menu_append_item(G_MENU(menu), menuitem);
		g_object_unref(menuitem);
	}

	popover_menu = (GtkPopoverMenu*)gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
	g_object_unref(menu);
	rcw_set_button_popover(toggle, popover_menu);
	cnnwin->priv->in_popdown = TRUE;
	g_signal_connect(popover_menu, "closed", G_CALLBACK(rcw_leave_popdown), cnnwin);
	gtk_popover_popup(GTK_POPOVER(popover_menu));

	g_signal_connect(G_OBJECT(popover_menu), "closed", G_CALLBACK(rcw_toolbar_switch_page_popdown),
			 cnnwin);

}

static void rco_update_toolbar_autofit_button(RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnobj->cnnwin->priv;
	GtkButton *toolitem;
	RemminaScaleMode sc;

	toolitem = priv->toolitem_autofit;
	if (toolitem) {
		if (priv->view_mode != SCROLLED_WINDOW_MODE) {
			gtk_widget_set_sensitive(GTK_WIDGET(toolitem), FALSE);
		} else {
			sc = get_current_allowed_scale_mode(cnnobj, NULL, NULL);
			gtk_widget_set_sensitive(GTK_WIDGET(toolitem), sc == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_NONE);
		}
	}
}

static void rco_change_scalemode(RemminaConnectionObject *cnnobj, gboolean bdyn, gboolean bscale)
{
	RemminaScaleMode scalemode;
	RemminaConnectionWindowPriv *priv = cnnobj->cnnwin->priv;

	if (bdyn)
		scalemode = REMMINA_PROTOCOL_WIDGET_SCALE_MODE_DYNRES;
	else if (bscale)
		scalemode = REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED;
	else
		scalemode = REMMINA_PROTOCOL_WIDGET_SCALE_MODE_NONE;

	remmina_protocol_widget_set_current_scale_mode(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), scalemode);
	remmina_file_set_int(cnnobj->remmina_file, "scale", scalemode);
	gtk_widget_set_sensitive(GTK_WIDGET(priv->scaler_option_button), scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED);
	gtk_widget_set_sensitive(gtk_widget_get_parent(GTK_WIDGET(priv->scaler_option_button)), scalemode == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED);
	rco_update_toolbar_autofit_button(cnnobj);

	remmina_protocol_widget_call_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
						     REMMINA_PROTOCOL_FEATURE_TYPE_SCALE, 0);

	if (cnnobj->cnnwin->priv->view_mode != SCROLLED_WINDOW_MODE)
		rco_check_resize(cnnobj);
	if (GTK_IS_SCROLLED_WINDOW(cnnobj->scrolled_container)) {
		rco_set_scrolled_policy(scalemode, GTK_SCROLLED_WINDOW(cnnobj->scrolled_container));
	}
}

static void rcw_toolbar_dynres(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	gboolean bdyn, bscale, plugin_has_dynres, plugin_can_scale;
	RemminaConnectionObject *cnnobj;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	if (cnnobj->connected) {
		bdyn = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle));
		bscale = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(cnnobj->cnnwin->priv->toolitem_scale));

		plugin_has_dynres = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
									REMMINA_PROTOCOL_FEATURE_TYPE_DYNRESUPDATE);

		plugin_can_scale = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
									REMMINA_PROTOCOL_FEATURE_TYPE_SCALE);

		if (!(plugin_has_dynres && cnnobj->dynres_unlocked))
			bdyn = FALSE;

		if (!plugin_can_scale)
			bscale = FALSE;

		if (bdyn && bscale)
			bscale = FALSE;

		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toggle), bdyn);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cnnobj->cnnwin->priv->toolitem_scale), bscale);

		rco_change_scalemode(cnnobj, bdyn, bscale);
	}
}

static void rcw_toolbar_scaled_mode(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	gboolean bdyn, bscale, plugin_has_dynres, plugin_can_scale;
	RemminaConnectionObject *cnnobj;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	if (cnnobj->connected) {
		bdyn = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(cnnobj->cnnwin->priv->toolitem_dynres));
		bscale = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle));

		plugin_has_dynres = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
									REMMINA_PROTOCOL_FEATURE_TYPE_DYNRESUPDATE);

		plugin_can_scale = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
									REMMINA_PROTOCOL_FEATURE_TYPE_SCALE);

		if ((!plugin_has_dynres || !cnnobj->dynres_unlocked))
			bdyn = FALSE;

		if (!plugin_can_scale)
			bscale = FALSE;

		if (bdyn && bscale){
			bdyn = FALSE;
			gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cnnobj->cnnwin->priv->toolitem_dynres), FALSE);
		}

		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cnnobj->cnnwin->priv->toolitem_dynres), bdyn);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toggle), bscale);

		rco_change_scalemode(cnnobj, bdyn, bscale);
	}
}

static void rcw_create_toolbar_connection_menu(GSimpleActionGroup* actions, RemminaConnectionWindow *cnnwin){
	RemminaConnectionObject *cnnobj;
	GMenu *menu;
	GMenuItem *menuitem;
	gchar filename[MAX_PATH_LEN];
	GDir *dir;
	gchar *remmina_data_dir;

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	menu = cnnobj->connections_menu = g_menu_new();

	// get all groups
	remmina_data_dir = remmina_file_get_datadir();
	dir = g_dir_open(remmina_data_dir, 0, NULL);
	char* groups = remmina_file_manager_get_groups();

	// create a sub_menu for each group
	GHashTable* group_map = g_hash_table_new(g_str_hash, g_str_equal); 
	char* group_name = groups ? strtok(groups, ",") : NULL;
	while (group_name != NULL){
		GMenu* submenu = g_menu_new();
		GMenuItem* subitem = g_menu_item_new_submenu(group_name, G_MENU_MODEL(submenu));
		g_menu_append_item(menu, subitem);
		g_object_unref(subitem);
		g_object_unref(submenu);
		g_hash_table_insert(group_map, group_name, submenu);
		group_name = strtok(NULL, ",");
	}
	
	if (dir != NULL) {
		/* Iterate all remote desktop profiles */
		const gchar* name;
		
		while ((name = g_dir_read_name(dir)) != NULL) {
			gchar* cfg_group = NULL;
			gchar* cfg_name = NULL;
			if (!g_str_has_suffix(name, ".remmina"))
				continue;
			g_snprintf(filename, sizeof(filename), "%s/%s", remmina_data_dir, name);

			//get info about the connection
			GKeyFile* gkeyfile = g_key_file_new();
			if (!g_key_file_load_from_file(gkeyfile, filename, G_KEY_FILE_NONE, NULL)) {
				g_key_file_free(gkeyfile);
				continue;
			}
			cfg_name = g_key_file_get_string(gkeyfile, "remmina", "name", NULL);
			cfg_group = g_key_file_get_string(gkeyfile, "remmina", "group", NULL);
			g_key_file_free(gkeyfile);
			if (cfg_name == NULL){
				g_free(cfg_group);
				continue;
			}
			gchar *detailed_action = NULL;
			gchar *new_name = NULL;

			rcw_create_action_names(&new_name, &detailed_action, name, "");

			GSimpleAction *action = g_simple_action_new (new_name, NULL);
			menuitem = g_menu_item_new(cfg_name, detailed_action);
			g_free(new_name);
			g_free(detailed_action);
			if (menuitem != NULL) {
				//add to group submenu
				if (cfg_group == NULL || cfg_group[0] == '\0'){
					g_menu_append_item(menu, G_MENU_ITEM(menuitem));
				}
				else{
					GMenu* submenu = g_hash_table_lookup(group_map, cfg_group);
					if (submenu != NULL){
						g_menu_append_item(submenu, menuitem);
					}
				}
				
				//save these to be accessed in callback 
				char* saved_filename = g_strdup(filename);
				g_object_set_data_full(G_OBJECT(action), "filename", (gpointer)saved_filename, g_free);

				g_signal_connect (action, "activate", G_CALLBACK (rcw_toolbar_menu_on_launch_item), menuitem);
				g_action_map_add_action (G_ACTION_MAP (actions), G_ACTION (action));
				g_object_unref(menuitem);
			}
			g_object_unref(action);
			g_free(cfg_name);
			g_free(cfg_group);
		}
		g_dir_close(dir);
	}
	g_hash_table_destroy(group_map);
	g_free(groups);
	g_free(remmina_data_dir);
}


static void rcw_create_toolbar_actions(GSimpleActionGroup* actions, RemminaConnectionWindow *cnnwin){
	RemminaConnectionObject *cnnobj;
	const RemminaProtocolFeature *feature;
	const gchar *domain;
	gboolean enabled;
	gchar group[] = "a"; //Each radio menu needs a unique name, so start at 'a' and increment by one each time
	const char* label = NULL;

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;
	gboolean pref_separator = FALSE;


	domain = remmina_protocol_widget_get_domain(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));
	cnnobj->toolbar_menu = (GtkWidget*)g_menu_new();
	cnnobj->preference_menu = (GtkWidget*)g_menu_new();
	for (feature = remmina_protocol_widget_get_features(REMMINA_PROTOCOL_WIDGET(cnnobj->proto)); feature && feature->type;
	     feature++) {
		if (feature->type == REMMINA_PROTOCOL_FEATURE_TYPE_TOOL){
			if (feature->opt1)
				label = g_dgettext(domain, (const gchar *)feature->opt1);

			enabled = remmina_protocol_widget_query_feature_by_ref(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), feature);
			if (enabled) {
				gchar *name = NULL;
				gchar *detailed_action = NULL;
				rcw_create_action_names(&name, &detailed_action, label, "");

				GSimpleAction *action = g_simple_action_new (name, NULL);
				GMenuItem* menuitem = g_menu_item_new(label, detailed_action);
				g_free(name);
				g_free(detailed_action);
				//save these to be accessed in callback 
				g_object_set_data(G_OBJECT(action), "feature-type", (gpointer)feature);
				g_object_set_data(G_OBJECT(action), "proto", (gpointer)cnnobj->proto);

				g_signal_connect (action, "activate", G_CALLBACK (rcw_run_feature), menuitem);
				g_action_map_add_action (G_ACTION_MAP (actions), G_ACTION (action));
				g_object_unref(action);

				g_menu_append_item(G_MENU(cnnobj->toolbar_menu), menuitem);
				g_object_unref(menuitem);
			}
		}
		else if (feature->type == REMMINA_PROTOCOL_FEATURE_TYPE_PREF){
			if (pref_separator){
				
			}
			enabled = remmina_protocol_widget_query_feature_by_ref(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), feature);
			switch (GPOINTER_TO_INT(feature->opt1)) {
				case REMMINA_PROTOCOL_FEATURE_PREF_RADIO: {
					GMenu* rad_menu = rcw_toolbar_preferences_radio(cnnobj, cnnobj->remmina_file, actions, feature,
									domain, enabled, group);
					g_menu_append_section(G_MENU(cnnobj->preference_menu), NULL, G_MENU_MODEL(rad_menu));
					g_object_unref(rad_menu);
					group[0] = group[0] + 1;
					break;
				}
				case REMMINA_PROTOCOL_FEATURE_PREF_CHECK:
					rcw_toolbar_preferences_check(cnnobj, actions, feature,
									(const gchar*)domain, (gboolean)enabled);
					break;
			}
		}
		
		else{
			continue;
		}
	}
}


static void rcw_toolbar_viewonly_mode(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	// Add viewonly mode to rcw toolbar
	// This will only be available to plugins that support viewonly
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;
	gboolean bactive = FALSE;

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) {
		return;
	}

	// When opening connection, take viewonly value from remmina file
	if (cnnobj->connected) {
		bactive = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle));
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cnnobj->cnnwin->priv->toolitem_viewonly), bactive);
	}

	// Update remmina file and let the plugin handle the viewonly
	remmina_file_set_int(cnnobj->remmina_file, "viewonly", bactive);
}

static void rcw_toolbar_multi_monitor_mode(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;

	if (cnnwin->priv->toolbar_is_reconfiguring) {
		return;
	}

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) {
		return;
	}

	if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle))) {
		REMMINA_DEBUG("Saving multimon as 1");
		remmina_file_set_int(cnnobj->remmina_file, "multimon", 1);
		remmina_file_save(cnnobj->remmina_file);
		cnnwin->priv->multi_mon = TRUE;

		if (cnnwin->priv->view_mode != VIEWPORT_FULLSCREEN_MODE &&
		    cnnwin->priv->view_mode != SCROLLED_FULLSCREEN_MODE) {
			rcw_switch_viewmode(cnnwin, cnnwin->priv->fss_view_mode);
			return;
		}

		rcw_create_widget_areas(cnnobj);
		rcw_show_widget_areas(cnnwin);

		if (cnnobj->connected) {
			rco_change_scalemode(cnnobj, TRUE, FALSE);
			rco_update_toolbar(cnnobj);
		}

		remmina_protocol_widget_call_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
				REMMINA_PROTOCOL_FEATURE_TYPE_MULTIMON, 0);
	} else {
		REMMINA_DEBUG("Saving multimon as 0");
		remmina_file_set_int(cnnobj->remmina_file, "multimon", 0);
		remmina_file_save(cnnobj->remmina_file);
		cnnwin->priv->multi_mon = FALSE;

		if (cnnwin->priv->multimon_areas != NULL) {
			rcw_dispose_widget_areas(cnnwin->priv);
		}

		remmina_protocol_widget_call_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
				REMMINA_PROTOCOL_FEATURE_TYPE_MULTIMON, 0);

		if (cnnobj->connected) {
			rco_update_toolbar(cnnobj);
		}
	}
}

static void rcw_toolbar_open_main(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;

	remmina_exec_command(REMMINA_COMMAND_MAIN, NULL);
}

static void rcw_toolbar_preferences_popdown(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	cnnobj->cnnwin->priv->sticky = FALSE;

	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cnnobj->cnnwin->priv->toolitem_preferences), FALSE);
	rcw_floating_toolbar_show(cnnwin, FALSE);
}

static void rcw_toolbar_menu_popdown(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnwin->priv;

	if (priv->toolbar_is_reconfiguring)
		return;

	priv->sticky = FALSE;

	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_menu), FALSE);
	rcw_floating_toolbar_show(cnnwin, FALSE);
}


static void rcw_toolbar_creds_popdown(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnwin->priv;

	if (priv->toolbar_is_reconfiguring) {
		return;
	}

	priv->sticky = FALSE;

	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_creds), FALSE);
	rcw_floating_toolbar_show(cnnwin, FALSE);
}

static void rcw_toolbar_tools_popdown(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnwin->priv;

	if (priv->toolbar_is_reconfiguring)
		return;

	priv->sticky = FALSE;

	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_tools), FALSE);
	rcw_floating_toolbar_show(cnnwin, FALSE);
}

static void rco_call_protocol_feature_radio(GSimpleAction* action, GVariant *data)
{
	TRACE_CALL(__func__);
	RemminaProtocolFeature *feature;
	const gchar* value;
	RemminaConnectionObject* cnnobj;

	feature = (RemminaProtocolFeature *)g_object_get_data(G_OBJECT(action), "feature-type");
	cnnobj = (RemminaConnectionObject *)g_object_get_data(G_OBJECT(action), "cnnobj");
	value = g_variant_get_string(data, NULL);

	remmina_file_set_string(cnnobj->remmina_file, (const gchar *)feature->opt2, (const gchar *)value);
	remmina_protocol_widget_call_feature_by_ref(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), feature);
	g_action_change_state(G_ACTION(action), data);
}

static void rco_call_protocol_feature_check(GSimpleAction* action, gpointer *data)
{
	TRACE_CALL(__func__);
	RemminaProtocolFeature *feature;
	gboolean value;
	RemminaConnectionObject* cnnobj;
	GVariant *state;

	state = g_action_get_state(G_ACTION(action));
	value = g_variant_get_boolean(state);
	g_variant_unref(state);
	gboolean new_state = value;

	feature = (RemminaProtocolFeature *)g_object_get_data(G_OBJECT(action), "feature-type");
	cnnobj = (RemminaConnectionObject *)g_object_get_data(G_OBJECT(action), "cnnobj");

	remmina_file_set_int(cnnobj->remmina_file, (const gchar *)feature->opt2, !value);
	g_action_change_state(G_ACTION(action), g_variant_new_boolean(!new_state));
	remmina_protocol_widget_call_feature_by_ref(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), feature);
}


static GMenu* rcw_toolbar_preferences_radio(RemminaConnectionObject *cnnobj, RemminaFile *remminafile,
				   GSimpleActionGroup* actions, const RemminaProtocolFeature *feature, const gchar *domain, gboolean enabled, gchar* group)
{
	TRACE_CALL(__func__);
	gint i;
	const gchar **list;
	const gchar *value;
	GVariantType* variant_type = g_variant_type_new("s");

	value = remmina_file_get_string(remminafile, (const gchar *)feature->opt2);
	list = (const gchar **)feature->opt3;
	GMenu* menu = g_menu_new();

	if (enabled && list) {
		const gchar *initial_state = value ? value : (list[0] ? list[0] : "");
		GSimpleAction *action = g_simple_action_new_stateful(group, variant_type, g_variant_new_string(initial_state));
		g_object_set_data(G_OBJECT(action), "feature-type", (gpointer)feature);
		g_object_set_data(G_OBJECT(action), "cnnobj", (gpointer)cnnobj);
		g_signal_connect(action, "activate", G_CALLBACK(rco_call_protocol_feature_radio), NULL);
		g_action_map_add_action(G_ACTION_MAP(actions), G_ACTION(action));
		g_object_unref(action);

		gchar *action_name = g_strdup_printf("rcw.%s", group);
		for (i = 0; list[i]; i += 2) {
			const char* label = g_dgettext(domain, list[i + 1]);
			GMenuItem* menuitem = g_menu_item_new(label, NULL);
			g_menu_item_set_action_and_target_value(menuitem, action_name, g_variant_new_string(list[i]));
			g_menu_append_item(G_MENU(menu), menuitem);
			g_object_unref(menuitem);
		}
		g_free(action_name);
	}
	g_variant_type_free(variant_type);
	return(menu);
}

static void rcw_toolbar_preferences_check(RemminaConnectionObject *cnnobj,
				   GSimpleActionGroup* actions, const RemminaProtocolFeature *feature,
				   const gchar *domain, gboolean enabled)
{
	TRACE_CALL(__func__);

	if (enabled) {
		gboolean initial_value = remmina_file_get_int(cnnobj->remmina_file, feature->opt2, 0);
		GVariant* variant = g_variant_new_boolean(initial_value);

		const char* label = g_dgettext(domain, (const gchar *)feature->opt3);
		gchar *name = NULL;
		gchar *detailed_action = NULL;
		rcw_create_action_names(&name, &detailed_action, label, "");

		GSimpleAction *action = g_simple_action_new_stateful (name, NULL, variant);

		GMenuItem* menuitem = g_menu_item_new(label, detailed_action);
		g_free(name);
		g_free(detailed_action);
		//save these to be accessed in callback 
		g_object_set_data(G_OBJECT(action), "feature-type", (gpointer)feature);
		g_object_set_data(G_OBJECT(action), "cnnobj", (gpointer)cnnobj);

		g_signal_connect (action, "activate", G_CALLBACK (rco_call_protocol_feature_check), NULL);
		g_action_map_add_action (G_ACTION_MAP (actions), G_ACTION (action));
		g_object_unref(action);

		g_menu_append_item(G_MENU(cnnobj->preference_menu), menuitem);
		g_object_unref(menuitem);
	} 
}

static void rcw_toolbar_preferences(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv;
	RemminaConnectionObject *cnnobj;
	GtkPopoverMenu* popover_menu;


	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;
	priv = cnnobj->cnnwin->priv;

	if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle)))
		return;

	priv->sticky = TRUE;


	popover_menu = (GtkPopoverMenu *)gtk_popover_menu_new_from_model(G_MENU_MODEL(cnnobj->preference_menu));
	rcw_set_button_popover(toggle, popover_menu);
	cnnwin->priv->in_popdown = TRUE;
	g_signal_connect(popover_menu, "closed", G_CALLBACK(rcw_leave_popdown), cnnwin);
	gtk_popover_popup(GTK_POPOVER(popover_menu));
	
	g_signal_connect(G_OBJECT(popover_menu), "closed", G_CALLBACK(rcw_toolbar_preferences_popdown), cnnwin);
}

static void rcw_toolbar_menu_on_launch_item(GSimpleAction *action, GVariant *variant, gpointer data)
{
	TRACE_CALL(__func__);
	gchar *s;

	s = (gchar*)g_object_get_data(G_OBJECT(action), "filename");
	if (s != NULL) {
		remmina_exec_command(REMMINA_COMMAND_CONNECT, s);
	}
}

static void rcw_toolbar_menu(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv;
	RemminaConnectionObject *cnnobj;
	GtkPopoverMenu* popover_menu;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	REMMINA_DEBUG("Clicked the menu");
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;
	priv = cnnobj->cnnwin->priv;

	if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle)))
		return;

	priv->sticky = TRUE;


	popover_menu = (GtkPopoverMenu*)gtk_popover_menu_new_from_model(G_MENU_MODEL(cnnobj->connections_menu));
	rcw_set_button_popover(toggle, popover_menu);
	cnnwin->priv->in_popdown = TRUE;
	g_signal_connect(popover_menu, "closed", G_CALLBACK(rcw_leave_popdown), cnnwin);
	gtk_popover_popup(GTK_POPOVER(popover_menu));
	
	g_signal_connect(G_OBJECT(popover_menu), "closed", G_CALLBACK(rcw_toolbar_menu_popdown), cnnwin);
}





static void rcw_toolbar_creds_send_username(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = (RemminaConnectionObject *)data;

	if (cnnobj == NULL || cnnobj->proto == NULL || cnnobj->remmina_file == NULL) {
		return;
	}

	const gchar *username = remmina_file_get_string(cnnobj->remmina_file, "username");
	if (username != NULL) {
		remmina_protocol_widget_send_keystrokes(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), (gchar *)username);
	}
}

static void rcw_toolbar_creds_send_password(GSimpleAction *action, GVariant *param, gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = (RemminaConnectionObject *)data;

	if (cnnobj == NULL || cnnobj->proto == NULL || cnnobj->remmina_file == NULL) {
		return;
	}

	const gchar *password = remmina_file_get_string(cnnobj->remmina_file, "password");
	if (password != NULL) {
		remmina_protocol_widget_send_keystrokes(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), (gchar *)password);
	}
}

static void rcw_toolbar_creds(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv;
	RemminaConnectionObject *cnnobj;
	GtkPopoverMenu *popover_menu;
	GMenu *menu;
	GMenuItem *menuitem;

	if (cnnwin->priv->toolbar_is_reconfiguring) {
		return;
	}
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) {
		return;
	}
	priv = cnnobj->cnnwin->priv;

	if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle))) {
		return;
	}

	const gchar *username = remmina_file_get_string(cnnobj->remmina_file, "username");
	const gchar *password = remmina_file_get_string(cnnobj->remmina_file, "password");

	if (username == NULL && password == NULL) {
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toggle), FALSE);
		return;
	}

	priv->sticky = TRUE;

	menu = g_menu_new();

	if (username != NULL) {
		menuitem = g_menu_item_new(_("Insert username"), "rcw.insert_username");
		g_menu_append_item(menu, menuitem);
		g_object_unref(menuitem);
	}

	if (password != NULL) {
		menuitem = g_menu_item_new(_("Insert password"), "rcw.insert_password");
		g_menu_append_item(menu, menuitem);
		g_object_unref(menuitem);
	}

	popover_menu = (GtkPopoverMenu *)gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
	g_object_unref(menu);
	rcw_set_button_popover(toggle, popover_menu);

	cnnwin->priv->in_popdown = TRUE;
	g_signal_connect(popover_menu, "closed", G_CALLBACK(rcw_leave_popdown), cnnwin);
	gtk_popover_popup(GTK_POPOVER(popover_menu));

	g_signal_connect(G_OBJECT(popover_menu), "closed", G_CALLBACK(rcw_toolbar_creds_popdown), cnnwin);
}

static void rcw_toolbar_tools(GtkWidget *toggle, RemminaConnectionWindow *cnnwin){
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv;
	RemminaConnectionObject *cnnobj;
	GtkPopoverMenu* popover_menu;


	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;
	priv = cnnobj->cnnwin->priv;

	if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle)))
		return;

	priv->sticky = TRUE;


	popover_menu = (GtkPopoverMenu*)gtk_popover_menu_new_from_model(G_MENU_MODEL(cnnobj->toolbar_menu));
	rcw_set_button_popover(toggle, popover_menu);
	cnnwin->priv->in_popdown = TRUE;
	g_signal_connect(popover_menu, "closed", G_CALLBACK(rcw_leave_popdown), cnnwin);
	gtk_popover_popup(GTK_POPOVER(popover_menu));
	
	g_signal_connect(G_OBJECT(popover_menu), "closed", G_CALLBACK(rcw_toolbar_tools_popdown), cnnwin);
}


static void rcw_toolbar_duplicate(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	RemminaConnectionObject *cnnobj;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	remmina_file_save(cnnobj->remmina_file);

	remmina_exec_command(REMMINA_COMMAND_CONNECT, cnnobj->remmina_file->filename);
}

static void rcw_toolbar_edit_pref(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	RemminaConnectionObject *cnnobj;

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))
		|| cnnobj->remmina_file == NULL
		|| cnnobj->remmina_file->filename == NULL) return;
	GtkWidget* widget = remmina_file_editor_new_from_filename(cnnobj->remmina_file->filename);
	
	if (widget) {
		gtk_window_set_transient_for(GTK_WINDOW(widget), GTK_WINDOW(cnnobj->cnnwin));
		gtk_widget_show(widget);
	}
}

static void rcw_toolbar_screenshot(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	cairo_t *cr;
	gint width, height;
	GString *pngstr;
	gchar *pngname;
	gchar *tmp_path;
	gchar date_buf[32];
	GtkAlertDialog *dialog;
	RemminaProtocolWidget *gp;
	RemminaPluginScreenshotData rpsd;
	RemminaConnectionObject *cnnobj;
	cairo_surface_t *srcsurface;
	cairo_format_t cairo_format;
	cairo_surface_t *surface;
	int stride;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	GDateTime *date = g_date_time_new_now_utc();

	// We will take a screenshot of the currently displayed RemminaProtocolWidget.
	gp = REMMINA_PROTOCOL_WIDGET(cnnobj->proto);

	//generate screenshot name
	tmp_path = g_strdup_printf("%s/%s.png",
				   remmina_pref.screenshot_path,
				   remmina_pref.screenshot_name);
	pngstr = g_string_new(tmp_path);
	g_free(tmp_path);
	remmina_utils_string_replace_all(pngstr, "%p",
					 remmina_file_get_string(cnnobj->remmina_file, "name"));
	remmina_utils_string_replace_all(pngstr, "%h",
					 remmina_file_get_string(cnnobj->remmina_file, "server"));
	g_snprintf(date_buf, sizeof(date_buf), "%d", g_date_time_get_year(date));
	remmina_utils_string_replace_all(pngstr, "%Y", date_buf);
	g_snprintf(date_buf, sizeof(date_buf), "%02d", g_date_time_get_month(date));
	remmina_utils_string_replace_all(pngstr, "%m", date_buf);
	g_snprintf(date_buf, sizeof(date_buf), "%02d", g_date_time_get_day_of_month(date));
	remmina_utils_string_replace_all(pngstr, "%d", date_buf);
	g_snprintf(date_buf, sizeof(date_buf), "%02d", g_date_time_get_hour(date));
	remmina_utils_string_replace_all(pngstr, "%H", date_buf);
	g_snprintf(date_buf, sizeof(date_buf), "%02d", g_date_time_get_minute(date));
	remmina_utils_string_replace_all(pngstr, "%M", date_buf);
	g_snprintf(date_buf, sizeof(date_buf), "%02d", g_date_time_get_second(date));
	remmina_utils_string_replace_all(pngstr, "%S", date_buf);
	g_date_time_unref(date);
	pngname = g_string_free(pngstr, FALSE);

	// Ask the plugin if it can give us a screenshot
	if (remmina_protocol_widget_plugin_screenshot(gp, &rpsd)) {
		// Good, we have a screenshot from the plugin !

		REMMINA_DEBUG("Screenshot from plugin: w=%d h=%d bpp=%d bytespp=%d\n",
			      rpsd.width, rpsd.height, rpsd.bitsPerPixel, rpsd.bytesPerPixel);

		width = rpsd.width;
		height = rpsd.height;

		if (rpsd.bitsPerPixel == 32)
			cairo_format = CAIRO_FORMAT_ARGB32;
		else if (rpsd.bitsPerPixel == 24)
			cairo_format = CAIRO_FORMAT_RGB24;
		else
			cairo_format = CAIRO_FORMAT_RGB16_565;

		stride = cairo_format_stride_for_width(cairo_format, width);

		srcsurface = cairo_image_surface_create_for_data(rpsd.buffer, cairo_format, width, height, stride);
		// Transfer the PixBuf in the main clipboard selection

		surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, width, height);
		cr = cairo_create(surface);
		cairo_set_source_surface(cr, srcsurface, 0, 0);
		cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
		cairo_paint(cr);
		cairo_surface_destroy(srcsurface);

		free(rpsd.buffer);


		cairo_surface_write_to_png(surface, pngname);

		/* send a desktop notification */
		if (g_file_test(pngname, G_FILE_TEST_EXISTS))
			remmina_public_send_notification("remmina-screenshot-is-ready-id", _("Screenshot taken"), pngname);

		//Clean up and return.
		cairo_destroy(cr);
		cairo_surface_destroy(surface);
	} else {
		// The plugin is not releasing us a screenshot, just try to catch one via GTK

		/* Warn the user if image is distorted */
		if (cnnobj->plugin_can_scale &&
		    get_current_allowed_scale_mode(cnnobj, NULL, NULL) == REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED) {
			dialog = gtk_alert_dialog_new(_("Turn off scaling to avoid screenshot distortion."));
			gtk_alert_dialog_set_modal(dialog, TRUE);
			gtk_alert_dialog_show(dialog, NULL);
			g_object_unref(dialog);
		}

		// Capture the widget render node and render it to a PNG texture using the window's renderer
		GtkWidget *widget = GTK_WIDGET(gp);
		GtkWidget *parent = gtk_widget_get_parent(widget);
		GtkNative *native = gtk_widget_get_native(widget);
		if (native != NULL && parent != NULL) {
			GdkPaintable *paintable = gtk_widget_paintable_new(widget);
			GtkSnapshot *child_snapshot = gtk_snapshot_new();
			gtk_widget_snapshot_child(parent, widget, child_snapshot);
			GskRenderNode *child_node = gtk_snapshot_free_to_node(child_snapshot);

			GtkSnapshot *snapshot = gtk_snapshot_new();
			gdk_paintable_snapshot(paintable, snapshot, gtk_widget_get_width(widget), gtk_widget_get_height(widget));
			GskRenderNode *render_node = gtk_snapshot_free_to_node(snapshot);
			if (render_node == NULL) {
				render_node = child_node;
				child_node = NULL;
			}
			if (child_node != NULL) {
				gsk_render_node_unref(child_node);
			}
			if (render_node != NULL) {
				GskRenderer *renderer = gtk_native_get_renderer(native);
				if (renderer != NULL) {
					GdkTexture *texture = gsk_renderer_render_texture(renderer, render_node, NULL);
					if (texture != NULL) {
						gdk_texture_save_to_png(texture, pngname);
						g_object_unref(texture);
					}
				}
				gsk_render_node_unref(render_node);
			}
			g_object_unref(paintable);
		}
		if (g_file_test(pngname, G_FILE_TEST_EXISTS)) {
			remmina_public_send_notification("remmina-screenshot-is-ready-id", _("Screenshot taken"), pngname);
		}
	}
	g_free(pngname);
}

static void rcw_toolbar_minimize(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;

	rcw_floating_toolbar_show(cnnwin, FALSE);
	gtk_window_minimize(GTK_WINDOW(cnnwin));
	rcw_iconify_widget_areas(cnnwin);
}

static void rcw_toolbar_disconnect(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;
	rco_disconnect_current_page(cnnobj);
}

static void rcw_toolbar_reconnect(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;
	gchar *filename = NULL;
	RemminaFile *remminafile = NULL;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;
	if (!cnnobj->remmina_file) return;

	if (cnnobj->remmina_file->filename) {
		filename = g_strdup(cnnobj->remmina_file->filename);
	} else {
		remminafile = remmina_file_dup(cnnobj->remmina_file);
	}

	if (cnnobj->connected) {
		rcw_toolbar_disconnect(toggle, cnnwin);
	}

	if (filename) {
		rcw_open_from_filename(filename);
		g_free(filename);
	} else if (remminafile) {
		rcw_open_from_file(remminafile);
	}
}

static void rcw_toolbar_grab(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	gboolean capture;
	RemminaConnectionObject *cnnobj;

	if (cnnwin->priv->toolbar_is_reconfiguring)
		return;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	capture = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle));

	if (cnnobj->connected){
		remmina_file_set_int(cnnobj->remmina_file, "keyboard_grab", capture);
	}

	rcw_keyboard_grab_request(cnnobj, capture && cnnobj->connected);

	rco_update_toolbar(cnnobj);
}

static void rcw_toolbar_invert_scroll(GtkWidget *toggle, RemminaConnectionWindow *cnnwin)
{
	gboolean capture;
	RemminaConnectionObject *cnnobj;

	if (cnnwin->priv->toolbar_is_reconfiguring){
		return;
	}

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) {
		return;
	}

	capture = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle));
	
	if (cnnobj->connected && cnnobj->proto) {
		remmina_file_set_int(cnnobj->remmina_file, "invert_scroll", capture);
	}
}

static GtkWidget *
rcw_create_toolbar(RemminaConnectionWindow *cnnwin, gint mode, gboolean is_floating)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnwin->priv;
	RemminaConnectionObject *cnnobj;
	GtkBox *toolbar;
	GtkWidget *toolitem;
	GtkWidget *widget;
	GtkWidget *arrow;
	GdkDisplay *display;
	gint n_monitors;

	display = gdk_display_get_default();
	n_monitors = g_list_model_get_n_items(gdk_display_get_monitors(display));

	cnnobj = rcw_get_visible_cnnobj(cnnwin);

	priv->toolbar_is_reconfiguring = TRUE;

	toolbar = (GtkBox*)gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_add_css_class (GTK_WIDGET(toolbar), "toolbar");

	/* Main actions */
	if (is_floating){
			/* The pin button */
		toolitem = gtk_toggle_button_new();
		gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-pin-down-symbolic");
		gtk_box_append((toolbar), toolitem);
		gtk_widget_set_focus_on_click(GTK_WIDGET(toolitem), FALSE);
		gtk_widget_set_name(GTK_WIDGET(toolitem), "remmina-pin-button");
		g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_pin), cnnwin);
		priv->pin_button = GTK_WIDGET(toolitem);
		priv->pin_down = remmina_pref.toolbar_pin_down;
		rcw_update_pin(cnnwin);
	}


	/* Menu */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "view-more-symbolic");
	//gtk_button_set_label(GTK_BUTTON(toolitem), _("_Menu"));
	gtk_widget_set_tooltip_text(toolitem, _("Menu"));
	gtk_box_append((toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_menu), cnnwin);
	priv->toolitem_menu = GTK_BUTTON(toolitem);

	/* Open Main window */
	toolitem = gtk_button_new_with_label("Open Remmina Main window");
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "go-home-symbolic");
	gtk_widget_set_tooltip_text(toolitem, _("Open the Remmina main window"));
	gtk_box_append((toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_open_main), cnnwin);

	priv->toolitem_new = GTK_BUTTON(toolitem);

	/* Duplicate session */
	toolitem = gtk_button_new_with_label("Duplicate connection");
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-duplicate-symbolic");
	gtk_widget_set_tooltip_text(toolitem, _("Duplicate current connection"));
	gtk_box_append((toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_duplicate), cnnwin);
	if (!cnnobj)
		gtk_widget_set_sensitive(GTK_WIDGET(toolitem), FALSE);

	priv->toolitem_duplicate = GTK_BUTTON(toolitem);

	/* Separator */
	toolitem = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append((toolbar), toolitem);

	/* Auto-Fit */
	toolitem = gtk_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-fit-window-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Resize the window to fit in remote resolution"),
			remmina_pref.shortcutkey_autofit, 0);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_autofit), cnnwin);
	priv->toolitem_autofit = GTK_BUTTON(toolitem);
	gtk_box_append((toolbar), toolitem);


	/* Fullscreen toggle */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-fullscreen-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Toggle fullscreen mode"),
			remmina_pref.shortcutkey_fullscreen, 0);
	gtk_box_append((toolbar), toolitem);
	priv->toolitem_fullscreen = GTK_BUTTON(toolitem);
	if (kioskmode) {
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toolitem), FALSE);
	} else {
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toolitem), mode != SCROLLED_WINDOW_MODE);
		g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_fullscreen), cnnwin);
	}

	/* Fullscreen drop-down options */
	toolitem = gtk_button_new();
	gtk_box_append((toolbar), toolitem);
	widget = gtk_toggle_button_new();
	//gtk_container_set_border_width(GTK_CONTAINER(widget), 0);
	//gtk_button_set_relief(GTK_BUTTON(widget), GTK_RELIEF_NONE);

	gtk_widget_set_focus_on_click(GTK_WIDGET(widget), FALSE);
	if (remmina_pref.small_toolbutton)
		gtk_widget_set_name(widget, "remmina-small-button");

	gtk_button_set_child(GTK_BUTTON(toolitem), widget);
	arrow = gtk_image_new_from_icon_name("org.remmina.Remmina-pan-down-symbolic");

	gtk_button_set_child(GTK_BUTTON(widget), arrow);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_fullscreen_option), cnnwin);
	priv->fullscreen_option_button = widget;
	if (mode == SCROLLED_WINDOW_MODE)
		gtk_widget_set_sensitive(GTK_WIDGET(widget), FALSE);

	/* Multi monitor */
	if (n_monitors > 1) {
		toolitem = gtk_toggle_button_new();
		gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-multi-monitor-symbolic");
		rcw_set_tooltip(GTK_WIDGET(toolitem), _("Multi monitor"),
				remmina_pref.shortcutkey_multimon, 0);
		gtk_box_append(GTK_BOX(toolbar), toolitem);
		g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_multi_monitor_mode), cnnwin);
		priv->toolitem_multimon = GTK_BUTTON(toolitem);
		if (!cnnobj)
			gtk_widget_set_sensitive(GTK_WIDGET(toolitem), FALSE);
		else
			gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toolitem),
							  remmina_file_get_int(cnnobj->remmina_file, "multimon", FALSE));
	}

	/* Dynamic Resolution Update */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-dynres-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Toggle dynamic resolution update"),
			remmina_pref.shortcutkey_dynres, 0);
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_dynres), cnnwin);
	priv->toolitem_dynres = GTK_BUTTON(toolitem);

	/* Scaler button */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-scale-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Toggle scaled mode"), remmina_pref.shortcutkey_scale, 0);
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_scaled_mode), cnnwin);
	priv->toolitem_scale = GTK_BUTTON(toolitem);

	/* View only mode */
	// Widget set_sensitive setting is determined in rco_update_toolbar by the plugin protocol
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-password-reveal-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("View only mode"), remmina_pref.shortcutkey_viewonly, 0);
	gtk_widget_set_name(GTK_WIDGET(toolitem), "viewonly");
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_viewonly_mode), cnnwin);
	priv->toolitem_viewonly = GTK_BUTTON(toolitem);

	/* Scaler aspect ratio dropdown menu */
	toolitem = gtk_button_new();
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	widget = gtk_toggle_button_new();
	gtk_widget_set_focus_on_click(GTK_WIDGET(widget), FALSE);

	if (remmina_pref.small_toolbutton)
		gtk_widget_set_name(widget, "remmina-small-button");
	gtk_button_set_child(GTK_BUTTON(toolitem), widget);
	arrow = gtk_image_new_from_icon_name("org.remmina.Remmina-pan-down-symbolic");

	gtk_button_set_child(GTK_BUTTON(widget), arrow);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_scaler_option), cnnwin);
	priv->scaler_option_button = widget;

	/* Separator */
	toolitem = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(toolbar), toolitem);

	/* Switch tabs */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-switch-page-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Switch tab pages"), remmina_pref.shortcutkey_prevtab,
			remmina_pref.shortcutkey_nexttab);
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_switch_page), cnnwin);
	priv->toolitem_switch_page = GTK_BUTTON(toolitem);

	/* Grab keyboard button */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-keyboard-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Grab all keyboard events"),
			remmina_pref.shortcutkey_grab, 0);
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_grab), cnnwin);
	priv->toolitem_grab = GTK_BUTTON(toolitem);
	if (!cnnobj)
		gtk_widget_set_sensitive(GTK_WIDGET(toolitem), FALSE);
	else {
		const gchar *protocol = remmina_file_get_string(cnnobj->remmina_file, "protocol");
		if (g_strcmp0(protocol, "SFTP") == 0 || g_strcmp0(protocol, "SSH") == 0)
			gtk_widget_set_sensitive(GTK_WIDGET(toolitem), FALSE);
	}

	/* Invert Scroll button */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "input-mouse-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Invert scroll direction"),
			remmina_pref.shortcutkey_invert_scroll, 0);
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_invert_scroll), cnnwin);
	priv->toolitem_invert_scroll = GTK_BUTTON(toolitem);
	if (!cnnobj){
		gtk_widget_set_sensitive(GTK_WIDGET(toolitem), FALSE);
	}

	/* Preferences */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-preferences-system-symbolic");
	gtk_widget_set_tooltip_text(toolitem, _("Preferences"));
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_preferences), cnnwin);
	priv->toolitem_preferences = GTK_BUTTON(toolitem);

	/* Tools */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-system-run-symbolic");
	gtk_widget_set_tooltip_text(toolitem, _("Tools"));
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_tools), cnnwin);
	priv->toolitem_tools = GTK_BUTTON(toolitem);

	/* Credentials */
	toolitem = gtk_toggle_button_new();
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "lock-symbolic");
	gtk_widget_set_tooltip_text(toolitem, _("Credentials"));
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "toggled", G_CALLBACK(rcw_toolbar_creds), cnnwin);
	priv->toolitem_creds = GTK_BUTTON(toolitem);

	/* Separator */
	toolitem = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(toolbar), toolitem);

	toolitem = gtk_button_new_with_label( "_Screenshot");
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-camera-photo-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Screenshot"), remmina_pref.shortcutkey_screenshot, 0);
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_screenshot), cnnwin);
	priv->toolitem_screenshot = GTK_BUTTON(toolitem);


	toolitem = gtk_button_new_with_label("_Edit_pref");
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "edit-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Edit Preferences"), remmina_pref.shortcutkey_screenshot, 0);
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_edit_pref), cnnwin);
	priv->toolitem_edit_pref =  GTK_BUTTON(toolitem);

	/* Separator */
	toolitem = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(toolbar), toolitem);

	/* Minimize */
	toolitem = gtk_button_new_with_label("_Bottom");
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-go-bottom-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Minimize window"), remmina_pref.shortcutkey_minimize, 0);
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_minimize), cnnwin);
	if (kioskmode)
		gtk_widget_set_sensitive(GTK_WIDGET(toolitem), FALSE);

	/* Reconnect */
	toolitem = gtk_button_new_with_label("_Reconnect");
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-reconnect-symbolic");
	gtk_widget_set_tooltip_text(GTK_WIDGET(toolitem), _("Reconnect"));
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_reconnect), cnnwin);


	/* Disconnect */
	toolitem = gtk_button_new_with_label("_Disconnect");
	gtk_button_set_icon_name(GTK_BUTTON(toolitem), "org.remmina.Remmina-disconnect-symbolic");
	rcw_set_tooltip(GTK_WIDGET(toolitem), _("Disconnect"), remmina_pref.shortcutkey_disconnect, 0);
	gtk_box_append(GTK_BOX(toolbar), toolitem);
	g_signal_connect(G_OBJECT(toolitem), "clicked", G_CALLBACK(rcw_toolbar_disconnect), cnnwin);

	priv->toolbar_is_reconfiguring = FALSE;
	return GTK_WIDGET(toolbar);
}

static void rcw_place_toolbar(GtkBox *toolbar, GtkGrid *grid, GtkWidget *sibling, int toolbar_placement)
{
	/* Place the toolbar inside the grid and set its orientation */

	if (toolbar_placement == TOOLBAR_PLACEMENT_LEFT || toolbar_placement == TOOLBAR_PLACEMENT_RIGHT)
		gtk_orientable_set_orientation(GTK_ORIENTABLE(toolbar), GTK_ORIENTATION_VERTICAL);
	else
		gtk_orientable_set_orientation(GTK_ORIENTABLE(toolbar), GTK_ORIENTATION_HORIZONTAL);


	switch (toolbar_placement) {
	case TOOLBAR_PLACEMENT_TOP:
		gtk_widget_set_hexpand(GTK_WIDGET(toolbar), TRUE);
		gtk_widget_set_vexpand(GTK_WIDGET(toolbar), FALSE);
		gtk_grid_attach_next_to(GTK_GRID(grid), GTK_WIDGET(toolbar), sibling, GTK_POS_TOP, 1, 1);
		break;
	case TOOLBAR_PLACEMENT_RIGHT:
		gtk_widget_set_vexpand(GTK_WIDGET(toolbar), TRUE);
		gtk_widget_set_hexpand(GTK_WIDGET(toolbar), FALSE);
		gtk_grid_attach_next_to(GTK_GRID(grid), GTK_WIDGET(toolbar), sibling, GTK_POS_RIGHT, 1, 1);
		break;
	case TOOLBAR_PLACEMENT_BOTTOM:
		gtk_widget_set_hexpand(GTK_WIDGET(toolbar), TRUE);
		gtk_widget_set_vexpand(GTK_WIDGET(toolbar), FALSE);
		gtk_grid_attach_next_to(GTK_GRID(grid), GTK_WIDGET(toolbar), sibling, GTK_POS_BOTTOM, 1, 1);
		break;
	case TOOLBAR_PLACEMENT_LEFT:
		gtk_widget_set_vexpand(GTK_WIDGET(toolbar), TRUE);
		gtk_widget_set_hexpand(GTK_WIDGET(toolbar), FALSE);
		gtk_grid_attach_next_to(GTK_GRID(grid), GTK_WIDGET(toolbar), sibling, GTK_POS_LEFT, 1, 1);
		break;
	}
}

static void rco_update_toolbar(RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnobj->cnnwin->priv;
	GtkWidget *toolitem;
	gboolean bval, dynres_avail, scale_avail, viewonly_avail;
	gboolean test_floating_toolbar;
	RemminaScaleMode scalemode;

	priv->toolbar_is_reconfiguring = TRUE;

	rco_update_toolbar_autofit_button(cnnobj);

	toolitem = GTK_WIDGET(priv->toolitem_switch_page);
	if (kioskmode)
		bval = FALSE;
	else
		bval = (gtk_notebook_get_n_pages(GTK_NOTEBOOK(priv->notebook)) > 1);
	gtk_widget_set_sensitive(GTK_WIDGET(toolitem), bval);

	if (cnnobj->remmina_file->filename)
		gtk_widget_set_sensitive(GTK_WIDGET(priv->toolitem_duplicate), TRUE);
	else
		gtk_widget_set_sensitive(GTK_WIDGET(priv->toolitem_duplicate), FALSE);

	scalemode = get_current_allowed_scale_mode(cnnobj, &dynres_avail, &scale_avail);
	gtk_widget_set_sensitive(GTK_WIDGET(priv->toolitem_dynres), dynres_avail && cnnobj->connected);
	gtk_widget_set_sensitive(GTK_WIDGET(priv->toolitem_scale), scale_avail && cnnobj->connected);

	viewonly_avail = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), REMMINA_PROTOCOL_FEATURE_TYPE_VIEWONLY);
	gtk_widget_set_sensitive(GTK_WIDGET(priv->toolitem_viewonly), viewonly_avail && cnnobj->connected);
	if (viewonly_avail && cnnobj->connected) {
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cnnobj->cnnwin->priv->toolitem_viewonly), remmina_file_get_int(cnnobj->remmina_file, "viewonly", 0)==0? FALSE: TRUE);
	}

	switch (scalemode) {
	case REMMINA_PROTOCOL_WIDGET_SCALE_MODE_NONE:
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_dynres), FALSE);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_scale), FALSE);
		gtk_widget_set_sensitive(GTK_WIDGET(priv->scaler_option_button), FALSE);
		gtk_widget_set_sensitive(gtk_widget_get_parent(GTK_WIDGET(priv->scaler_option_button)), FALSE);
		break;
	case REMMINA_PROTOCOL_WIDGET_SCALE_MODE_SCALED:
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_dynres), FALSE);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_scale), TRUE);
		gtk_widget_set_sensitive(GTK_WIDGET(priv->scaler_option_button), TRUE && cnnobj->connected);
		gtk_widget_set_sensitive(gtk_widget_get_parent(GTK_WIDGET(priv->scaler_option_button)), FALSE);
		break;
	case REMMINA_PROTOCOL_WIDGET_SCALE_MODE_DYNRES:
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_dynres), TRUE);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->toolitem_scale), FALSE);
		gtk_widget_set_sensitive(GTK_WIDGET(priv->scaler_option_button), FALSE);
		gtk_widget_set_sensitive(gtk_widget_get_parent(GTK_WIDGET(priv->scaler_option_button)), FALSE);
		break;
	}

	/* REMMINA_PROTOCOL_FEATURE_TYPE_MULTIMON */
	toolitem = (GtkWidget*)priv->toolitem_multimon;
	if (toolitem) {
		gint hasmultimon = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
										 REMMINA_PROTOCOL_FEATURE_TYPE_MULTIMON);
		gboolean is_multimon = remmina_file_get_int(cnnobj->remmina_file, "multimon", FALSE) && hasmultimon;

		gtk_widget_set_sensitive(GTK_WIDGET(toolitem), cnnobj->connected);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toolitem), is_multimon);
		gtk_widget_set_sensitive(GTK_WIDGET(toolitem), hasmultimon);
		if (is_multimon) {
			gtk_widget_set_sensitive(GTK_WIDGET(priv->toolitem_scale), FALSE);
			gtk_widget_set_sensitive(GTK_WIDGET(priv->scaler_option_button), FALSE);
		}
	}

	toolitem = (GtkWidget*)priv->toolitem_grab;
	gtk_widget_set_sensitive(GTK_WIDGET(toolitem), cnnobj->connected);
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toolitem),
					  remmina_file_get_int(cnnobj->remmina_file, "keyboard_grab", FALSE));
	const gchar *protocol = remmina_file_get_string(cnnobj->remmina_file, "protocol");
	if (g_strcmp0(protocol, "SFTP") == 0 || g_strcmp0(protocol, "SSH") == 0) {
		gtk_widget_set_sensitive(GTK_WIDGET(toolitem), FALSE);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toolitem), FALSE);
		remmina_file_set_int(cnnobj->remmina_file, "keyboard_grab", FALSE);
	}

	toolitem = GTK_WIDGET(priv->toolitem_invert_scroll);
	if (toolitem) {
		gint hasinvertscroll = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
										 REMMINA_PROTOCOL_FEATURE_TYPE_INVERT_SCROLL);
		gtk_widget_set_sensitive(GTK_WIDGET(toolitem), hasinvertscroll && cnnobj->connected);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toolitem),
						  remmina_file_get_int(cnnobj->remmina_file, "invert_scroll", FALSE));
	}

	toolitem = (GtkWidget*)priv->toolitem_preferences;
	gtk_widget_set_sensitive(GTK_WIDGET(toolitem), cnnobj->connected);
	bval = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
							     REMMINA_PROTOCOL_FEATURE_TYPE_PREF);
	gtk_widget_set_sensitive(GTK_WIDGET(toolitem), bval && cnnobj->connected);

	toolitem = (GtkWidget*)priv->toolitem_tools;
	bval = remmina_protocol_widget_query_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
							     REMMINA_PROTOCOL_FEATURE_TYPE_TOOL);
	gtk_widget_set_sensitive(GTK_WIDGET(toolitem), bval && cnnobj->connected);

	gtk_widget_set_sensitive(GTK_WIDGET(priv->toolitem_screenshot), cnnobj->connected);

	if (cnnobj->remmina_file != NULL && cnnobj->remmina_file->filename != NULL) {
		gtk_widget_show(GTK_WIDGET(cnnobj->cnnwin->priv->toolitem_edit_pref));
	}

	gtk_window_set_title(GTK_WINDOW(cnnobj->cnnwin), remmina_file_get_string(cnnobj->remmina_file, "name"));

	test_floating_toolbar = (priv->floating_toolbar_widget != NULL);

	if (test_floating_toolbar) {
		GdkRGBA rgba;
		gchar *bg;
		char css[256];

		bg = g_strdup(remmina_pref.grab_color);
		if (!gdk_rgba_parse(&rgba, bg)) {
			REMMINA_DEBUG("%s cannot be parsed as a color", bg);
			g_free(bg);
			bg = g_strdup("#00FF00");
		} else {
			REMMINA_DEBUG("Using %s as background color", bg);
		}

		snprintf(css, 256, " \
				.green { \
					background: %s; \
					color: black; \
				}", bg);
				REMMINA_DEBUG("Using %s as css color", css);
		static GtkCssProvider *provider = NULL;
		if (provider == NULL) {
			provider = gtk_css_provider_new();
			GdkDisplay *display = gdk_display_get_default();
			gtk_style_context_add_provider_for_display(display,
				GTK_STYLE_PROVIDER(provider),
				GTK_STYLE_PROVIDER_PRIORITY_FALLBACK);
		}
		gtk_css_provider_load_from_string(provider, css);

		if (remmina_file_get_int(cnnobj->remmina_file, "keyboard_grab", FALSE)) {
			if (remmina_pref_get_boolean("grab_color_switch")) {
				gtk_widget_add_css_class(GTK_WIDGET(gtk_frame_get_child(GTK_FRAME(priv->overlay_ftb_fr))), "green");
			} else {
				gtk_widget_remove_css_class(GTK_WIDGET(gtk_frame_get_child(GTK_FRAME(priv->overlay_ftb_fr))), "green");
			}
		} else {
			gtk_widget_remove_css_class(GTK_WIDGET(gtk_frame_get_child(GTK_FRAME(priv->overlay_ftb_fr))), "green");
		}
		g_free(bg);
	}

	priv->toolbar_is_reconfiguring = FALSE;
}

static void rcw_set_toolbar_visibility(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnwin->priv;

	if (priv->view_mode == SCROLLED_WINDOW_MODE) {
		if (remmina_pref.hide_connection_toolbar)
			gtk_widget_set_visible(priv->toolbar, FALSE);
		else
			gtk_widget_set_visible(priv->toolbar, TRUE);
	}
}

#if DEBUG_KB_GRABBING
static void print_crossing_event(GdkEvent *event) {
	const char *event_name;

	switch (gdk_crossing_event_get_detail(event)) {
	case GDK_NOTIFY_ANCESTOR: event_name = "GDK_NOTIFY_ANCESTOR"; break;
	case GDK_NOTIFY_VIRTUAL: event_name = "GDK_NOTIFY_VIRTUAL"; break;
	case GDK_NOTIFY_NONLINEAR: event_name = "GDK_NOTIFY_NONLINEAR"; break;
	case GDK_NOTIFY_NONLINEAR_VIRTUAL: event_name = "GDK_NOTIFY_NONLINEAR_VIRTUAL"; break;
	case GDK_NOTIFY_UNKNOWN: event_name = "GDK_NOTIFY_UNKNOWN"; break;
	case GDK_NOTIFY_INFERIOR: event_name = "GDK_NOTIFY_INFERIOR"; break;
	default: event_name = "unknown";
	}
	REMMINA_DEBUG("DEBUG_KB_GRABBING: --- Crossing event detail: %s", event_name);
	switch (gdk_crossing_event_get_mode(event)) {
	case GDK_CROSSING_NORMAL: event_name = "GDK_CROSSING_NORMAL"; break;
	case GDK_CROSSING_GRAB: event_name = "GDK_CROSSING_GRAB"; break;
	case GDK_CROSSING_UNGRAB: event_name = "GDK_CROSSING_UNGRAB"; break;
	case GDK_CROSSING_GTK_GRAB: event_name = "GDK_CROSSING_GTK_GRAB"; break;
	case GDK_CROSSING_GTK_UNGRAB: event_name = "GDK_CROSSING_GTK_UNGRAB"; break;
	case GDK_CROSSING_STATE_CHANGED: event_name = "GDK_CROSSING_STATE_CHANGED"; break;
	case GDK_CROSSING_TOUCH_BEGIN: event_name = "GDK_CROSSING_TOUCH_BEGIN"; break;
	case GDK_CROSSING_TOUCH_END: event_name = "GDK_CROSSING_TOUCH_END"; break;
	case GDK_CROSSING_DEVICE_SWITCH: event_name = "GDK_CROSSING_DEVICE_SWITCH"; break;
	default: event_name = "unknown";
	}
	REMMINA_DEBUG("DEBUG_KB_GRABBING: --- Crossing event mode=%s", event_name);
}
#endif

static gboolean toolbar_display(gpointer user_data)
{
	RemminaConnectionWindow *cnnwin = (RemminaConnectionWindow *)user_data;
	if (cnnwin != NULL && cnnwin->priv != NULL) {
		cnnwin->priv->ftb_show_eventsource = 0;
		rcw_floating_toolbar_show(cnnwin, TRUE);
	}
	return G_SOURCE_REMOVE;
}

static gboolean rcw_floating_toolbar_on_enter(GtkWidget* self, gdouble x, gdouble y,
					      RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	if (cnnwin == NULL || cnnwin->priv == NULL)
		return TRUE;

	GtkStyleContext *style_context = gtk_widget_get_style_context(cnnwin->priv->overlay_ftb_fr);
	GtkBorder margin;
	gtk_style_context_get_margin(style_context, (&margin));
	if (cnnwin->priv->ftb_move_horiz >= 0 && x < cnnwin->priv->ftb_move_horiz + margin.left) {
		// the toolbar must not pop (the mouse pointer is not over the visible area, but on the left)
		return TRUE;
	}
	if (remmina_pref.fullscreen_toolbar_delay > 0) {
		if (cnnwin->priv->ftb_show_eventsource == 0) {
			cnnwin->priv->ftb_show_eventsource = g_timeout_add(
				remmina_pref.fullscreen_toolbar_delay * 1000,
				G_SOURCE_FUNC(toolbar_display),
				cnnwin);
		}
	} else {
		rcw_floating_toolbar_show(cnnwin, TRUE);
	}

	return TRUE;
}


static gboolean rcw_floating_toolbar_on_leave(GtkEventController *event_controller,
					      RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	if (cnnwin == NULL || cnnwin->priv == NULL)
		return TRUE;

	if (cnnwin->priv->ftb_show_eventsource) {
		g_source_remove(cnnwin->priv->ftb_show_eventsource);
		cnnwin->priv->ftb_show_eventsource = 0;
	}
	GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(event_controller));
	if (event == NULL){
		rcw_floating_toolbar_show(cnnwin, FALSE);
	}
	if (event && gdk_event_get_event_type(event) != GDK_LEAVE_NOTIFY) {
		rcw_floating_toolbar_show(cnnwin, FALSE);
	}

	return TRUE;
}


static gboolean rcw_on_enter_notify_event(GtkWidget *widget, GdkCrossingEvent *event,
					  gpointer user_data)
{
	TRACE_CALL(__func__);
#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: enter-notify-event on rcw received");
	print_crossing_event(event);
#endif
	return FALSE;
}



static gboolean rcw_on_leave_notify_event(GtkEventControllerMotion *event_controller, 
					  gpointer user_data)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindow *cnnwin = (RemminaConnectionWindow *)user_data;
	GdkEvent* event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(event_controller));
	if (event == NULL){
		return FALSE;
	}
#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: leave-notify-event on rcw received");
	print_crossing_event(event);
#endif

	if (gdk_crossing_event_get_mode(event) != GDK_CROSSING_NORMAL && gdk_crossing_event_get_mode(event) != GDK_CROSSING_UNGRAB) {
#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: ignored because mode is not GDK_CROSSING_NORMAL GDK_CROSSING_UNGRAB");
#endif
		return FALSE;
	}

	if (cnnwin->priv->delayed_grab_eventsourceid) {
		g_source_remove(cnnwin->priv->delayed_grab_eventsourceid);
		cnnwin->priv->delayed_grab_eventsourceid = 0;
	}

	RemminaConnectionObject *cnnobj = rcw_get_visible_cnnobj(cnnwin);
	rcw_keyboard_grab_request(cnnobj, gdk_crossing_event_get_mode(event) == GDK_CROSSING_UNGRAB);

	return FALSE;
}


static gboolean rco_leave_protocol_widget(GtkEventController *event_controller,
					  RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	GdkEvent* event = gtk_event_controller_get_current_event(event_controller);
	if (event == NULL){
		return FALSE;
	}
#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: received leave event on RCO.");
	print_crossing_event(event);
#endif

	if (cnnobj->cnnwin->priv->delayed_grab_eventsourceid) {
		g_source_remove(cnnobj->cnnwin->priv->delayed_grab_eventsourceid);
		cnnobj->cnnwin->priv->delayed_grab_eventsourceid = 0;
	}

	/* Ungrab only if the leave is due to normal mouse motion and not to an inferior */
	if (gdk_crossing_event_get_mode(event) == GDK_CROSSING_NORMAL && gdk_crossing_event_get_detail(event) != GDK_NOTIFY_INFERIOR) {
		rcw_keyboard_grab_request(cnnobj, FALSE);
	}
	if (gdk_crossing_event_get_mode(event) == GDK_CROSSING_UNGRAB) {
		rcw_keyboard_grab_request(cnnobj, FALSE);
	}

	return FALSE;
}


static gboolean rco_enter_protocol_widget(GtkWidget *event_controller,
				   gdouble x, gdouble y, RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	GdkEvent *event = gtk_event_controller_get_current_event((GtkEventController *)event_controller);
	if (event == NULL) {
		return FALSE;
	}
#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: enter on protocol widget event received");
	print_crossing_event(event);
#endif

	RemminaConnectionWindowPriv *priv = cnnobj->cnnwin->priv;
	if (!priv->sticky && gdk_crossing_event_get_mode(event) == GDK_CROSSING_NORMAL) {
		rcw_floating_toolbar_show(cnnobj->cnnwin, FALSE);
	}

	if (!cnnobj->connected) {
#if DEBUG_KB_GRABBING
		REMMINA_DEBUG("DEBUG_KB_GRABBING: Not connected yet, abort");
#endif
		return FALSE;
	}
	rcw_keyboard_grab_request(cnnobj, gdk_crossing_event_get_mode(event) != GDK_CROSSING_UNGRAB);
	rcw_set_active_pane(cnnobj->cnnwin, cnnobj);

	return FALSE;
}

static void rcw_focus_in(RemminaConnectionWindow *cnnwin)
{
	/* This function is the default signal handler for focus-in-event,
	 * but can also be called after a window focus state change event
	 * from rcw_state_event(). So expect to be called twice
	 * when cnnwin gains the focus */

	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) {
		return;
	}

	rcw_restore_widget_areas(cnnwin);
	rcw_keyboard_grab_request(cnnobj, TRUE);
}

static void rcw_focus_out(RemminaConnectionWindow *cnnwin)
{
	/* This function is the default signal handler for focus-out-event,
	 * but can also be called after a window focus state change event
	 * from rcw_state_event(). So expect to be called twice
	 * when cnnwin loses the focus */

	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	rcw_keyboard_grab_request(cnnobj, FALSE);

	cnnwin->priv->hostkey_activated = FALSE;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	if (REMMINA_IS_SCROLLED_VIEWPORT(cnnobj->scrolled_container))
		remmina_scrolled_viewport_remove_motion(REMMINA_SCROLLED_VIEWPORT(cnnobj->scrolled_container));

	if (cnnobj->proto && cnnobj->scrolled_container)
		remmina_protocol_widget_call_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
							     REMMINA_PROTOCOL_FEATURE_TYPE_UNFOCUS, 0);
}

static gboolean
rcw_floating_toolbar_hide(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnwin->priv;

	priv->hidetb_eventsource = 0;
	rcw_floating_toolbar_show(cnnwin, FALSE);
	return G_SOURCE_REMOVE;
}

static gboolean rcw_floating_toolbar_on_scroll(GtkWidget *widget, gdouble dx, gdouble dy, RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;
	GdkEvent* event = gtk_event_controller_get_current_event((GtkEventController*)widget);
	int opacity;

	cnnobj = rcw_get_visible_cnnobj(cnnwin);
	if (!cnnobj)
		return TRUE;

	opacity = remmina_file_get_int(cnnobj->remmina_file, "toolbar_opacity", 0);
	switch (gdk_scroll_event_get_direction(event)) {
	case GDK_SCROLL_UP:
		if (opacity > 0) {
			remmina_file_set_int(cnnobj->remmina_file, "toolbar_opacity", opacity - 1);
			rcw_update_toolbar_opacity(cnnwin);
			return TRUE;
		}
		break;
	case GDK_SCROLL_DOWN:
		if (opacity < TOOLBAR_OPACITY_LEVEL) {
			remmina_file_set_int(cnnobj->remmina_file, "toolbar_opacity", opacity + 1);
			rcw_update_toolbar_opacity(cnnwin);
			return TRUE;
		}
		break;
	case GDK_SCROLL_SMOOTH:
		double x = 0;
		double y = 0;
		gdk_scroll_event_get_deltas(event, &x, &y);
		if (y < 0 && opacity > 0) {
			remmina_file_set_int(cnnobj->remmina_file, "toolbar_opacity", opacity - 1);
			rcw_update_toolbar_opacity(cnnwin);
			return TRUE;
		}
		if (y > 0 && opacity < TOOLBAR_OPACITY_LEVEL) {
			remmina_file_set_int(cnnobj->remmina_file, "toolbar_opacity", opacity + 1);
			rcw_update_toolbar_opacity(cnnwin);
			return TRUE;
		}
		break;
	default:
		break;
	} 
	return TRUE;
}

static gboolean rcw_after_configure_scrolled(gpointer user_data)
{
	TRACE_CALL(__func__);
	gint width, height;
	//GdkWindowState s;
	gint ipg, npages;
	RemminaConnectionWindow *cnnwin;

	cnnwin = (RemminaConnectionWindow *)user_data;

	if (!cnnwin || !cnnwin->priv)
		return FALSE;

	//s = gdk_window_get_state(gtk_widget_get_window(GTK_WIDGET(cnnwin)));


	/* Changed window_maximize, window_width and window_height for all
	 * connections inside the notebook */
	npages = gtk_notebook_get_n_pages(GTK_NOTEBOOK(cnnwin->priv->notebook));
	for (ipg = 0; ipg < npages; ipg++) {
		RemminaConnectionObject *cnnobj;
		cnnobj = g_object_get_data(
			G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(cnnwin->priv->notebook), ipg)),
			"cnnobj");
		if (gtk_window_is_maximized(GTK_WINDOW(cnnwin))) {
			remmina_file_set_int(cnnobj->remmina_file, "window_maximize", TRUE);
		} else {
			gtk_window_get_default_size(GTK_WINDOW(cnnobj->cnnwin), &width, &height);
			remmina_file_set_int(cnnobj->remmina_file, "window_width", width);
			remmina_file_set_int(cnnobj->remmina_file, "window_height", height);
			remmina_file_set_int(cnnobj->remmina_file, "window_maximize", FALSE);
		}
	}
	cnnwin->priv->acs_eventsourceid = 0;
	return FALSE;
}

static gboolean rcw_on_configure(GtkWidget *widget,
				 gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindow *cnnwin;
	RemminaConnectionObject *cnnobj;

	if (!REMMINA_IS_CONNECTION_WINDOW(widget))
		return FALSE;

	cnnwin = (RemminaConnectionWindow *)widget;

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return FALSE;

	if (cnnwin->priv->acs_eventsourceid) {
		g_source_remove(cnnwin->priv->acs_eventsourceid);
		cnnwin->priv->acs_eventsourceid = 0;
	}
	GtkNative* native = gtk_widget_get_native((GTK_WIDGET(cnnwin)));
	if ( gtk_native_get_surface(native)
	    && cnnwin->priv->view_mode == SCROLLED_WINDOW_MODE)
		/* Under GNOME Shell we receive this configure_event BEFORE a window
		 * is really unmaximized, so we must read its new state and dimensions
		 * later, not now */
		cnnwin->priv->acs_eventsourceid = g_timeout_add(500, rcw_after_configure_scrolled, cnnwin);

	if (cnnwin->priv->view_mode != SCROLLED_WINDOW_MODE)
		/* Notify window of change so that scroll border can be hidden or shown if needed */
		rco_check_resize(cnnobj);
	return FALSE;
}

static void rcw_create_floating_toolbar(RemminaConnectionWindow *cnnwin, gint mode)
{
	TRACE_CALL(__func__);

	RemminaConnectionWindowPriv *priv = cnnwin->priv;
	GtkWidget *ftb_widget;
	GtkWidget *vbox;
	GtkWidget *hbox;

	GtkWidget *tb;


	/* A widget to be used for GtkOverlay for GTK >= 3.10 */
	ftb_widget = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	gtk_box_append(GTK_BOX(ftb_widget), vbox);

	tb = rcw_create_toolbar(cnnwin, mode, TRUE);
	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);


	if (remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM || 
		remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM_RIGHT || 
		remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM_LEFT) {
		gtk_box_append(GTK_BOX(vbox), hbox);
		gtk_box_append(GTK_BOX(vbox), tb);
	} else {
		gtk_box_append(GTK_BOX(vbox), tb);
		gtk_box_append(GTK_BOX(vbox), hbox);
	}

	priv->floating_toolbar_widget = ftb_widget;
}

static void rcw_toolbar_place_signal(RemminaConnectionWindow *cnnwin, gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv;

	priv = cnnwin->priv;
	/* Detach old toolbar widget and reattach in new position in the grid */
	if (priv->toolbar && priv->grid) {
		g_object_ref(priv->toolbar);
		gtk_grid_remove(GTK_GRID(priv->grid), priv->toolbar);
		rcw_place_toolbar(GTK_BOX(priv->toolbar), GTK_GRID(priv->grid), GTK_WIDGET(priv->notebook), remmina_pref.toolbar_placement);
		g_object_unref(priv->toolbar);
	}
}


static void rcw_init(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv;

	priv = g_new0(RemminaConnectionWindowPriv, 1);
	cnnwin->priv = priv;

	priv->view_mode = SCROLLED_WINDOW_MODE;
	if (kioskmode && kioskmode == TRUE)
		priv->view_mode = VIEWPORT_FULLSCREEN_MODE;

	priv->multimon_areas = NULL;
	priv->multimon_main_monitor = -1;

	priv->floating_toolbar_opacity = 1.0;
	priv->grab_pending_status = FALSE;
	priv->fss_view_mode = VIEWPORT_FULLSCREEN_MODE;
	priv->ss_width = 640;
	priv->ss_height = 480;
	priv->ss_maximized = FALSE;

	priv->ftb_move_horiz = 0;
	priv->ftb_move_vert = 0;

	remmina_widget_pool_register(GTK_WIDGET(cnnwin));
}

static gboolean rcw_focus_in_event(GtkEventControllerFocus *widget, gpointer user_data)
{
	TRACE_CALL(__func__);
#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: RCW focus-in-event received");
#endif
	rcw_focus_in((RemminaConnectionWindow *)user_data);
	return FALSE;
}

static gboolean rcw_focus_out_event(GtkEventControllerFocus *widget, gpointer user_data)
{
	TRACE_CALL(__func__);
#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: RCW focus-out-event received");
#endif
	rcw_focus_out((RemminaConnectionWindow *)user_data);
	return FALSE;
}

static gboolean rcw_map_event(GdkSurface *surface, gpointer data)
{
	TRACE_CALL(__func__);

	GtkWidget *widget = (GtkWidget *)gtk_native_get_for_surface(surface);
	if (widget == NULL) {
		return FALSE;
	}

	RemminaConnectionWindow *cnnwin = (RemminaConnectionWindow *)widget;
	RemminaConnectionObject *cnnobj;
	RemminaProtocolWidget *gp;

	if (cnnwin->priv->toolbar_is_reconfiguring) return FALSE;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return FALSE;

	gp = REMMINA_PROTOCOL_WIDGET(cnnobj->proto);
	REMMINA_DEBUG("Mapping: %s", gtk_widget_get_name(widget));
	if (remmina_protocol_widget_map_event(gp))
		REMMINA_DEBUG("Called plugin mapping function");
	return FALSE;
}

static gboolean rcw_unmap_event(GdkSurface *surface, gpointer data)
{
	TRACE_CALL(__func__);

	GtkWidget* widget = (GtkWidget*)gtk_native_get_for_surface(surface);
	if (widget == NULL){
		return FALSE;
	}

	RemminaConnectionWindow *cnnwin = (RemminaConnectionWindow *)widget;
	RemminaConnectionObject *cnnobj;
	RemminaProtocolWidget *gp;

	if (cnnwin->priv->toolbar_is_reconfiguring) return FALSE;
	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return FALSE;

	gp = REMMINA_PROTOCOL_WIDGET(cnnobj->proto);
	REMMINA_DEBUG("Unmapping: %s", gtk_widget_get_name(widget));
	if (remmina_protocol_widget_unmap_event(gp))
		REMMINA_DEBUG("Called plugin mapping function");
	return FALSE;
}

static gboolean rcw_map_event_fullscreen(gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;
	RemminaConnectionWindow* cnnwin = (RemminaConnectionWindow*)data;

	REMMINA_DEBUG("Mapping: %s", gtk_widget_get_name(GTK_WIDGET(cnnwin)));

	if (!REMMINA_IS_CONNECTION_WINDOW(cnnwin)) {
		REMMINA_DEBUG("Remmina Connection Window undefined, cannot go fullscreen");
		return FALSE;
	}

	cnnobj = rcw_get_visible_cnnobj((RemminaConnectionWindow *)cnnwin);
	if (!cnnobj) {
		REMMINA_DEBUG("Remmina Connection Object undefined, cannot go fullscreen");
		return FALSE;
	}

	RemminaProtocolWidget *gp = REMMINA_PROTOCOL_WIDGET(cnnobj->proto);

	if (!gp)
		REMMINA_DEBUG("Remmina Protocol Widget undefined, cannot go fullscreen");

	if (remmina_protocol_widget_get_multimon(gp) >= 1) {
		REMMINA_DEBUG("Fullscreen on main monitor");
		GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(cnnwin));
		GListModel *monitors = gdk_display_get_monitors(display);
		GdkMonitor *main_mon = NULL;
		if (cnnobj->cnnwin->priv->multimon_main_monitor >= 0 &&
		    cnnobj->cnnwin->priv->multimon_main_monitor < g_list_model_get_n_items(monitors)) {
			main_mon = GDK_MONITOR(g_list_model_get_item(monitors, cnnobj->cnnwin->priv->multimon_main_monitor));
		}
		if (main_mon) {
			gtk_window_fullscreen_on_monitor(GTK_WINDOW(cnnwin), main_mon);
			g_object_unref(main_mon);
		} else {
			gtk_window_fullscreen(GTK_WINDOW(cnnwin));
		}
		rcw_show_widget_areas(cnnobj->cnnwin);
	} else {
		REMMINA_DEBUG("Fullscreen on one monitor");

		if (remmina_pref.fullscreen_on_auto) {
			if (cnnwin->priv->active_monitor == NULL) {
				gtk_window_fullscreen(GTK_WINDOW(cnnwin));
			} else {
				gtk_window_fullscreen_on_monitor(GTK_WINDOW(cnnwin), cnnwin->priv->active_monitor);
			}
		} else {
			REMMINA_DEBUG("Fullscreen managed by WM or by the user, as per settings");
			gtk_window_fullscreen(GTK_WINDOW(cnnwin));
		}
	}

	if (remmina_protocol_widget_map_event(gp))
		REMMINA_DEBUG("Called plugin mapping function");

	return FALSE;
}


void rcw_property_notification_check(GObject* self, GParamSpec* pspec, gpointer user_data)
{
	if (GDK_IS_SURFACE(self) && strcmp(g_param_spec_get_name(pspec), "mapped") == 0) {
		GdkSurface* surface = GDK_SURFACE(self);
		if (gdk_surface_get_mapped(surface)){
			if (user_data != NULL){
				rcw_map_event_fullscreen(user_data);
			}else{
				rcw_map_event(surface, user_data);
			}
		}else{
			rcw_unmap_event(surface, user_data);
		}
	}

	if (GTK_IS_WIDGET(self) && (strcmp(g_param_spec_get_name(pspec), "default-width") == 0 || strcmp(g_param_spec_get_name(pspec), "default-height") == 0)) {
		rcw_on_configure(GTK_WIDGET(self), user_data);
	}
}






static RemminaConnectionWindow *
rcw_new(gboolean fullscreen, GdkMonitor* full_screen_target_monitor)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindow *cnnwin;

	cnnwin = RCW(g_object_new(REMMINA_TYPE_CONNECTION_WINDOW, NULL));
	cnnwin->priv->on_delete_confirm_mode = RCW_ONDELETE_CONFIRM_IF_2_OR_MORE;
	cnnwin->priv->active_monitor = full_screen_target_monitor;
	cnnwin->priv->in_popdown = FALSE;
	cnnwin->priv->multimon_main_monitor = -1;

	if (fullscreen){
		g_signal_connect(G_OBJECT(cnnwin), "notify", G_CALLBACK(rcw_property_notification_check), cnnwin);	
	}
	else{
		g_signal_connect(G_OBJECT(cnnwin), "notify", G_CALLBACK(rcw_property_notification_check), NULL);	
	}
		

	//gtk_container_set_border_width(GTK_CONTAINER(cnnwin), 0);
	g_signal_connect(G_OBJECT(cnnwin), "toolbar-place", G_CALLBACK(rcw_toolbar_place_signal), NULL);

	g_signal_connect(G_OBJECT(cnnwin), "close-request", G_CALLBACK(rcw_delete_event), NULL);
	g_signal_connect(G_OBJECT(cnnwin), "destroy", G_CALLBACK(rcw_destroy), NULL);

	/* Under Xorg focus-in-event and focus-out-event don’t work when keyboard is grabbed
	 * via gdk_device_grab. So we listen for window-state-event to detect focus in and focus out.
	 * But we must also listen focus-in-event and focus-out-event because some
	 * window managers missing _NET_WM_STATE_FOCUSED hint, does not update the window state
	 * in case of focus change */

	GtkEventControllerFocus* focus_event_controller = (GtkEventControllerFocus* )gtk_event_controller_focus_new();
	gtk_widget_add_controller(GTK_WIDGET(cnnwin), GTK_EVENT_CONTROLLER(focus_event_controller));
	g_signal_connect(focus_event_controller, "enter", G_CALLBACK(rcw_focus_in_event), cnnwin);
	g_signal_connect(focus_event_controller, "leave", G_CALLBACK(rcw_focus_out_event), cnnwin);


	GtkEventControllerMotion* motion_event_controller = (GtkEventControllerMotion*)gtk_event_controller_motion_new();
	gtk_widget_add_controller(GTK_WIDGET(cnnwin), GTK_EVENT_CONTROLLER(motion_event_controller));
	g_signal_connect(motion_event_controller, "enter", G_CALLBACK(rcw_on_enter_notify_event), cnnwin);
	g_signal_connect(motion_event_controller, "leave", G_CALLBACK(rcw_on_leave_notify_event), cnnwin);

	return cnnwin;
}

/* This function will be called for the first connection. A tag is set to the window so that
 * other connections can determine if whether a new tab should be append to the same window
 */
static void rcw_update_tag(RemminaConnectionWindow *cnnwin, RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	gchar *tag;

	switch (remmina_pref.tab_mode) {
	case REMMINA_TAB_BY_GROUP:
		tag = g_strdup(remmina_file_get_string(cnnobj->remmina_file, "group"));
		break;
	case REMMINA_TAB_BY_PROTOCOL:
		tag = g_strdup(remmina_file_get_string(cnnobj->remmina_file, "protocol"));
		break;
	default:
		tag = NULL;
		break;
	}
	g_object_set_data_full(G_OBJECT(cnnwin), "tag", tag, (GDestroyNotify)g_free);
}

void rcw_grab_focus(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;

	if (!(cnnobj = rcw_get_visible_cnnobj(cnnwin))) return;

	if (GTK_IS_WIDGET(cnnobj->proto))
		remmina_protocol_widget_grab_focus(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));
}

static GtkWidget *nb_find_page_by_cnnobj(GtkNotebook *notebook, RemminaConnectionObject *cnnobj)
{
	gint i, np;
	GtkWidget *found_page, *pg;

	if (cnnobj == NULL || cnnobj->cnnwin == NULL || cnnobj->cnnwin->priv == NULL)
		return NULL;
	if (cnnobj->tab_page && GTK_IS_WIDGET(cnnobj->tab_page)){
		return cnnobj->tab_page;
	}
	found_page = NULL;
	np = gtk_notebook_get_n_pages(cnnobj->cnnwin->priv->notebook);
	for (i = 0; i < np; i++) {
		pg = gtk_notebook_get_nth_page(cnnobj->cnnwin->priv->notebook, i);
		if (g_object_get_data(G_OBJECT(pg), "cnnobj") == cnnobj) {
			found_page = pg;
			break;
		}
		GList *list = g_object_get_data(G_OBJECT(pg), "cnnobj-list");
		if (g_list_find(list, cnnobj)) {
			found_page = pg;
			break;
		}
	}

	return found_page;
}

void cnnobj_cleanup(RemminaConnectionObject* cnnobj){
	TRACE_CALL(__func__);
	cnnobj->remmina_file = NULL;

	if (cnnobj->action_group) {
		g_object_unref(cnnobj->action_group);
		cnnobj->action_group = NULL;
	}
	if (cnnobj->toolbar_menu) {
		g_object_unref(cnnobj->toolbar_menu);
		cnnobj->toolbar_menu = NULL;
	}
	if (cnnobj->preference_menu) {
		g_object_unref(cnnobj->preference_menu);
		cnnobj->preference_menu = NULL;
	}
	if (cnnobj->connections_menu) {
		g_object_unref(cnnobj->connections_menu);
		cnnobj->connections_menu = NULL;
	}

	g_free(cnnobj);
}

static void rco_closewin(RemminaProtocolWidget *gp)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = gp->cnnobj;
	GtkWidget *page_to_remove;
	gboolean proto_was_unparented;

	if (!cnnobj || !cnnobj->cnnwin || !G_IS_OBJECT(cnnobj->cnnwin)) {
	    REMMINA_WARNING("Invalid cnnobj or cnnwin in rco_closewin");
	    return;
	}

	proto_was_unparented = (gtk_widget_get_parent(GTK_WIDGET(gp)) == NULL);

	if (cnnobj && cnnobj->scrolled_container && REMMINA_IS_SCROLLED_VIEWPORT(cnnobj->scrolled_container)) {
		REMMINA_DEBUG("deleting motion");
		remmina_scrolled_viewport_remove_motion(REMMINA_SCROLLED_VIEWPORT(cnnobj->scrolled_container));
	}

	if (cnnobj->cnnwin->priv && cnnobj->cnnwin->priv->grab_realize_source_id) {
		g_source_remove(cnnobj->cnnwin->priv->grab_realize_source_id);
		cnnobj->cnnwin->priv->grab_realize_source_id = 0;
	}

	if (cnnobj && cnnobj->cnnwin) {
		page_to_remove = nb_find_page_by_cnnobj(cnnobj->cnnwin->priv->notebook, cnnobj);
		if (page_to_remove) {
			GtkWidget *parent = cnnobj->scrolled_container ? gtk_widget_get_parent(cnnobj->scrolled_container) : NULL;
			GList *list = g_object_get_data(G_OBJECT(page_to_remove), "cnnobj-list");
			list = g_list_remove(list, cnnobj);
			g_object_set_data(G_OBJECT(page_to_remove), "cnnobj-list", list);

			if (parent && GTK_IS_PANED(parent)) {
				// This connection is inside a split pane. Collapse the paned and promote sibling
				GtkWidget *child1 = gtk_paned_get_start_child(GTK_PANED(parent));
				GtkWidget *child2 = gtk_paned_get_end_child(GTK_PANED(parent));
				GtkWidget *sibling = (child1 == cnnobj->scrolled_container) ? child2 : child1;
				GtkWidget *grandparent = gtk_widget_get_parent(parent);

				if (sibling) {
					g_object_ref(sibling);
					gtk_paned_set_start_child(GTK_PANED(parent), NULL);
					gtk_paned_set_end_child(GTK_PANED(parent), NULL);

					if (grandparent && GTK_IS_BOX(grandparent)) {
						gtk_box_remove(GTK_BOX(grandparent), parent);
						gtk_box_append(GTK_BOX(grandparent), sibling);
					} else if (grandparent && GTK_IS_PANED(grandparent)) {
						if (gtk_paned_get_start_child(GTK_PANED(grandparent)) == parent) {
							gtk_paned_set_start_child(GTK_PANED(grandparent), sibling);
						} else {
							gtk_paned_set_end_child(GTK_PANED(grandparent), sibling);
						}
					}
					g_object_unref(sibling);
				}

				cnnobj->aspectframe = NULL;
				cnnobj->viewport = NULL;
				cnnobj->scrolled_container = NULL;
				cnnobj->proto = NULL;

				if (g_object_get_data(G_OBJECT(page_to_remove), "active-cnnobj") == cnnobj) {
					RemminaConnectionObject *next_active = list ? (RemminaConnectionObject *)list->data : NULL;
					rcw_set_active_pane(cnnobj->cnnwin, next_active);
				} else {
					if (g_list_length(list) <= 1 && list) {
						RemminaConnectionObject *rem = (RemminaConnectionObject *)list->data;
						if (rem && rem->scrolled_container) {
							GtkStyleContext *ctx = gtk_widget_get_style_context(rem->scrolled_container);
							gtk_style_context_remove_class(ctx, "remmina-active-terminal-pane");
						}
					}
				}
			} else {
				// Last pane in tab, remove notebook page
				gtk_notebook_remove_page(
					cnnobj->cnnwin->priv->notebook,
					gtk_notebook_page_num(cnnobj->cnnwin->priv->notebook, page_to_remove));
				cnnobj->aspectframe = NULL;
				cnnobj->viewport = NULL;
				cnnobj->scrolled_container = NULL;
				cnnobj->proto = NULL;
			}
		}
	}
	if (cnnobj) {
		gp->cnnobj = NULL;
		cnnobj_cleanup(cnnobj);
	}
	if (proto_was_unparented) {
		g_object_unref(gp);
	}


	remmina_application_condexit(REMMINA_CONDEXIT_ONDISCONNECT);
}

static void rco_on_close_button_clicked(GtkButton *button, RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	GtkWidget *page = cnnobj->tab_page ? cnnobj->tab_page : (cnnobj->cnnwin && cnnobj->cnnwin->priv ? nb_find_page_by_cnnobj(cnnobj->cnnwin->priv->notebook, cnnobj) : NULL);
	if (page) {
		GList *list = g_object_get_data(G_OBJECT(page), "cnnobj-list");
		if (list && g_list_length(list) > 1) {
			GList *copy = g_list_copy(list);
			for (GList *l = copy; l != NULL; l = l->next) {
				RemminaConnectionObject *co = (RemminaConnectionObject *)l->data;
				if (co && REMMINA_IS_PROTOCOL_WIDGET(co->proto)) {
					if (!remmina_protocol_widget_is_closed((RemminaProtocolWidget *)co->proto))
						remmina_protocol_widget_close_connection(REMMINA_PROTOCOL_WIDGET(co->proto));
					else
						rco_closewin((RemminaProtocolWidget *)co->proto);
				}
			}
			g_list_free(copy);
			return;
		}
	}
	if (REMMINA_IS_PROTOCOL_WIDGET(cnnobj->proto)) {
		if (!remmina_protocol_widget_is_closed((RemminaProtocolWidget *)cnnobj->proto))
			remmina_protocol_widget_close_connection(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));
		else
			rco_closewin((RemminaProtocolWidget *)cnnobj->proto);
	}
}

static void rco_on_detach_tab_activate(gpointer unused, RemminaConnectionObject *cnnobj)
{
	RemminaConnectionWindow *newcnnwin;
	GtkNotebook *old_notebook, *new_notebook;
	gint current_page_index;
	GtkWidget *tab_content;

	old_notebook = GTK_NOTEBOOK(cnnobj->cnnwin->priv->notebook);
	tab_content = nb_find_page_by_cnnobj(old_notebook, cnnobj);
	if (!tab_content){
		return;
	} 
	current_page_index = gtk_notebook_page_num(old_notebook, tab_content);

	g_object_ref(tab_content);
	gtk_notebook_remove_page(old_notebook, current_page_index);

	newcnnwin = rcw_create_scrolled(0, 0, FALSE);
	new_notebook = GTK_NOTEBOOK(newcnnwin->priv->notebook);

	GtkWidget *label = rco_create_tab_label(cnnobj);
	gtk_notebook_append_page(new_notebook, tab_content, label);
	gtk_notebook_set_tab_reorderable(new_notebook, tab_content, TRUE);
	gtk_notebook_set_tab_detachable(new_notebook, tab_content, TRUE);
	gtk_widget_set_can_focus(gtk_widget_get_parent(label), FALSE);
	g_object_unref(tab_content);

	cnnobj->cnnwin = newcnnwin;
}

static void rco_on_detach_tab_action(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
	RemminaConnectionObject *cnnobj = (RemminaConnectionObject *)user_data;
	rco_on_detach_tab_activate(NULL, cnnobj);
}

static void rco_on_tab_label_button_press(GtkGestureClick *gesture, gint n_press, gdouble x, gdouble y, gpointer user_data)
{
	RemminaConnectionObject *cnnobj = (RemminaConnectionObject *)user_data;

	if (gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture)) == MOUSE_BUTTON_RIGHT) {
		GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));

		// Build the menu
		GMenu *menu = g_menu_new();
		GMenuItem *menuitem = g_menu_item_new(_("Detach Tab"), "tab.detach_tab");
		g_menu_append_item(menu, menuitem);
		g_object_unref(menuitem);

		GtkWidget *popover_menu = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
		g_object_unref(menu);

		// Insert action group directly onto the popover menu so action resolution succeeds
		GSimpleActionGroup *actions = g_simple_action_group_new();
		GSimpleAction *detach_action = g_simple_action_new("detach_tab", NULL);
		g_signal_connect(G_OBJECT(detach_action), "activate", G_CALLBACK(rco_on_detach_tab_action), cnnobj);
		g_action_map_add_action(G_ACTION_MAP(actions), G_ACTION(detach_action));
		g_object_unref(detach_action);

		gtk_widget_insert_action_group(popover_menu, "tab", G_ACTION_GROUP(actions));
		g_object_unref(actions);

		GdkRectangle coords = {.x = (int)x, .y = (int)y, .width = 0, .height = 0};
		gtk_widget_set_parent(popover_menu, widget);
		gtk_popover_set_pointing_to(GTK_POPOVER(popover_menu), &coords);
		gtk_popover_set_has_arrow(GTK_POPOVER(popover_menu), FALSE);
		gtk_popover_set_autohide(GTK_POPOVER(popover_menu), TRUE);

		// Clean up the popover after closing without prematurely destroying action dispatch
		g_signal_connect_swapped(popover_menu, "closed", G_CALLBACK(g_idle_add_once), (gpointer)gtk_widget_unparent);

		gtk_popover_popup(GTK_POPOVER(popover_menu));
	}
}

static GtkWidget *rco_create_tab_label(RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	GtkWidget *hbox;
	GtkWidget *widget;
	GtkButton *button;

	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);

	widget = gtk_image_new_from_icon_name(remmina_file_get_icon_name(cnnobj->remmina_file));
	gtk_box_append(GTK_BOX(hbox), widget);

	gchar* label = g_strdup(remmina_file_get_string(cnnobj->remmina_file, "name"));
	if (label && strlen(label) > 100){
		label[99] = 0;
	}
	widget = gtk_label_new(label);
	g_free(label);

	gtk_widget_set_valign(widget, GTK_ALIGN_CENTER);
	gtk_widget_set_halign(widget, GTK_ALIGN_CENTER);

	gtk_box_append(GTK_BOX(hbox), widget);

	button = (GtkButton*)gtk_button_new();      // The "x" to close the tab
	gtk_widget_set_focus_on_click(GTK_WIDGET(widget), FALSE);
	gtk_widget_set_name(GTK_WIDGET(button), "remmina-small-button");

	widget = gtk_image_new_from_icon_name("window-close");
	gtk_button_set_child(button, widget);

	gtk_box_append(GTK_BOX(hbox), GTK_WIDGET(button));

	g_signal_connect(G_OBJECT(button), "clicked", G_CALLBACK(rco_on_close_button_clicked), cnnobj);

	GtkGesture *gesture = gtk_gesture_click_new();
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(gesture), 0);
	g_signal_connect(gesture, "pressed", G_CALLBACK(rco_on_tab_label_button_press), cnnobj);
	gtk_widget_add_controller(hbox, GTK_EVENT_CONTROLLER(gesture));

	return hbox;
}

static GtkWidget *rco_create_tab_page(RemminaConnectionObject *cnnobj)
{
	GtkWidget *page;

	page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_name(page, "remmina-tab-page");


	return page;
}

static GtkWidget *rcw_append_new_page(RemminaConnectionWindow *cnnwin, RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	GtkWidget *page, *label;
	GtkNotebook *notebook;

	notebook = cnnwin->priv->notebook;

	page = rco_create_tab_page(cnnobj);
	g_object_set_data(G_OBJECT(page), "cnnobj", cnnobj);
	label = rco_create_tab_label(cnnobj);

	cnnobj->cnnwin = cnnwin;
	cnnobj->tab_page = page;

	gtk_notebook_append_page(notebook, page, label);
	gtk_notebook_set_tab_reorderable(notebook, page, TRUE);
	gtk_notebook_set_tab_detachable(notebook, page, TRUE);
	/* This trick prevents the tab label from being focused */
	gtk_widget_set_can_focus(gtk_widget_get_parent(label), FALSE);

	if (gtk_widget_get_parent(cnnobj->scrolled_container) != NULL)
		printf("REMMINA WARNING in %s: scrolled_container already has a parent\n", __func__);
	gtk_box_append(GTK_BOX(page), cnnobj->scrolled_container);

	GList *list = g_list_append(NULL, cnnobj);
	g_object_set_data(G_OBJECT(page), "cnnobj-list", list);
	g_object_set_data(G_OBJECT(page), "active-cnnobj", cnnobj);

	gtk_widget_show(page);

	return page;
}


static void rcw_update_notebook(RemminaConnectionWindow *cnnwin, GtkWidget* child)
{
	TRACE_CALL(__func__);
	GtkNotebook *notebook;
	gint n;
	RemminaConnectionObject *cnnobj_newpage;

	notebook = GTK_NOTEBOOK(cnnwin->priv->notebook);
	cnnobj_newpage = (RemminaConnectionObject *)g_object_get_data(G_OBJECT(child), "cnnobj");
	if (cnnobj_newpage){
		cnnobj_newpage->cnnwin = cnnwin;
	}

	
	switch (cnnwin->priv->view_mode) {
	case SCROLLED_WINDOW_MODE:
		n = gtk_notebook_get_n_pages(notebook);
		gtk_notebook_set_show_tabs(notebook, remmina_pref.always_show_tab ? TRUE : n > 1);
		gtk_notebook_set_show_border(notebook, remmina_pref.always_show_tab ? TRUE : n > 1);
		break;
	default:
		gtk_notebook_set_show_tabs(notebook, FALSE);
		gtk_notebook_set_show_border(notebook, FALSE);
		break;
	}
}

static gboolean rcw_on_switch_page_finalsel(gpointer user_data)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv;
	RemminaConnectionObject *cnnobj;

	if (!user_data)
		return FALSE;

	cnnobj = (RemminaConnectionObject *)user_data;
	if (!cnnobj->cnnwin)
		return FALSE;

	priv = cnnobj->cnnwin->priv;

	if (GTK_IS_WIDGET(cnnobj->cnnwin)) {
		rcw_floating_toolbar_show(cnnobj->cnnwin, TRUE);
		if (!priv->hidetb_eventsource)
			priv->hidetb_eventsource = g_timeout_add(TB_HIDE_TIME_TIME, (GSourceFunc)
								 rcw_floating_toolbar_hide, cnnobj->cnnwin);
		rco_update_toolbar(cnnobj);
		rcw_grab_focus(cnnobj->cnnwin);
		if (cnnobj->connected) {
			rcw_keyboard_grab_request(cnnobj, remmina_file_get_int(cnnobj->remmina_file, "keyboard_grab", FALSE));
		}
		if (priv->view_mode != SCROLLED_WINDOW_MODE)
			rco_check_resize(cnnobj);
	}
	if (priv != NULL){
		priv->spf_eventsourceid = 0;
	}
	
	return FALSE;
}

static void rcw_on_switch_page(GtkNotebook *notebook, GtkWidget *newpage, guint page_num,
			       RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindowPriv *priv = cnnwin->priv;
	RemminaConnectionObject *cnnobj_newpage;

	cnnobj_newpage = g_object_get_data(G_OBJECT(newpage), "active-cnnobj");
	if (!cnnobj_newpage)
		cnnobj_newpage = g_object_get_data(G_OBJECT(newpage), "cnnobj");
	if (priv->spf_eventsourceid)
		g_source_remove(priv->spf_eventsourceid);
	priv->spf_eventsourceid = g_idle_add(rcw_on_switch_page_finalsel, cnnobj_newpage);
}

static void rcw_on_page_added(GtkNotebook *notebook, GtkWidget *child, guint page_num,
			      RemminaConnectionWindow *cnnwin)
{
	if (gtk_notebook_get_n_pages(GTK_NOTEBOOK(cnnwin->priv->notebook)) > 0)
		rcw_update_notebook(cnnwin, child);
}

static void rcw_on_page_removed(GtkNotebook *notebook, GtkWidget *child, guint page_num,
				RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	if (gtk_notebook_get_n_pages(GTK_NOTEBOOK(cnnwin->priv->notebook)) <= 0) {
		rcw_dispose_widget_areas(cnnwin->priv);
		gtk_window_destroy(GTK_WINDOW(cnnwin));
	}
}

static GtkNotebook *
rcw_on_notebook_create_window(GtkNotebook *notebook, GtkWidget *page, gpointer data)
{
	/* This signal callback is called by GTK when a detachable tab is dropped on the root window
	 * or in an existing window */

	TRACE_CALL(__func__);
	RemminaConnectionWindow *srccnnwin;
	RemminaConnectionWindow *dstcnnwin;
	RemminaConnectionObject *cnnobj;
	// GdkSurface *surface;
	gchar *srctag;
	gint width, height;



	cnnobj = (RemminaConnectionObject *)g_object_get_data(G_OBJECT(page), "cnnobj");
	srccnnwin = RCW(gtk_widget_get_root(GTK_WIDGET(notebook)));

	dstcnnwin = NULL;

	if (srccnnwin == dstcnnwin)
		return NULL;

	if (gtk_notebook_get_n_pages(GTK_NOTEBOOK(srccnnwin->priv->notebook)) == 1 && !dstcnnwin)
		return notebook;

	

	if (!dstcnnwin) {
		/* Drop is directed to a new rcw: create a new scrolled window to accommodate
		 * the dropped connectionand move our cnnobj there. Width and
		 * height of the new window are cloned from the current window */
		srctag = (gchar *)g_object_get_data(G_OBJECT(srccnnwin), "tag");
		gtk_window_get_default_size(GTK_WINDOW(srccnnwin), &width, &height);
		dstcnnwin = rcw_create_scrolled(width, height, FALSE);  // New dropped window is never maximized
		g_object_set_data_full(G_OBJECT(dstcnnwin), "tag", g_strdup(srctag), (GDestroyNotify)g_free);
		/* when returning, GTK will move the whole tab to the new notebook.
		 * Prepare cnnobj to be hosted in the new cnnwin */
		cnnobj->cnnwin = dstcnnwin;
	} else {
		cnnobj->cnnwin = dstcnnwin;
	}

	remmina_protocol_widget_set_hostkey_func(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
						 (RemminaHostkeyFunc)rcw_hostkey_func);

	return GTK_NOTEBOOK(cnnobj->cnnwin->priv->notebook);
}

static GtkNotebook *
rcw_create_notebook(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	GtkNotebook *notebook;

	notebook = GTK_NOTEBOOK(gtk_notebook_new());
	gtk_notebook_set_group_name(notebook, "remmina-rcw-group");

	gtk_notebook_set_scrollable(GTK_NOTEBOOK(notebook), TRUE);

	g_signal_connect(G_OBJECT(notebook), "create-window", G_CALLBACK(rcw_on_notebook_create_window), NULL);
	g_signal_connect(G_OBJECT(notebook), "switch-page", G_CALLBACK(rcw_on_switch_page), cnnwin);
	g_signal_connect(G_OBJECT(notebook), "page-added", G_CALLBACK(rcw_on_page_added), cnnwin);
	g_signal_connect(G_OBJECT(notebook), "page-removed", G_CALLBACK(rcw_on_page_removed), cnnwin);
	gtk_widget_set_focusable(GTK_WIDGET(notebook), FALSE);
	return notebook;
}

/* Create a scrolled toplevel window */
static RemminaConnectionWindow *rcw_create_scrolled(gint width, gint height, gboolean maximize)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindow *cnnwin;
	GtkWidget *grid;
	GtkWidget *toolbar;
	GtkNotebook *notebook;
	GtkSettings *settings = gtk_settings_get_default();
	GtkDragSource* drag_source;
	GdkContentProvider* content;
    GtkDropTarget *drop_target;

	cnnwin = rcw_new(FALSE, NULL);
	gtk_widget_set_name(GTK_WIDGET(cnnwin), "remmina-connection-window-scrolled");
	gtk_widget_realize(GTK_WIDGET(cnnwin));
	g_signal_connect(gtk_native_get_surface(GTK_NATIVE(cnnwin)), "notify", G_CALLBACK(rcw_property_notification_check), NULL);

	gtk_window_set_default_size(GTK_WINDOW(cnnwin), width, height);
	remmina_theme_apply();

	/* Create the toolbar */
	toolbar = rcw_create_toolbar(cnnwin, SCROLLED_WINDOW_MODE, FALSE);

	/* Create the notebook */
	notebook = rcw_create_notebook(cnnwin);

	/* Create the grid container for toolbars+notebook and populate it */
	grid = gtk_grid_new();


	gtk_grid_attach(GTK_GRID(grid), GTK_WIDGET(notebook), 0, 0, 1, 1);

	gtk_widget_set_hexpand(GTK_WIDGET(notebook), TRUE);
	gtk_widget_set_vexpand(GTK_WIDGET(notebook), TRUE);

	rcw_place_toolbar(GTK_BOX(toolbar), GTK_GRID(grid), GTK_WIDGET(notebook), remmina_pref.toolbar_placement);

	gtk_window_set_child(GTK_WINDOW(cnnwin), grid);

	drag_source = gtk_drag_source_new();

	content = gdk_content_provider_new_typed(G_TYPE_OBJECT, toolbar);
	gtk_drag_source_set_content(drag_source, content);
	g_object_unref(content);
	gtk_widget_add_controller(GTK_WIDGET(toolbar), (GtkEventController*)drag_source);
	

	drop_target = gtk_drop_target_new(G_TYPE_OBJECT, GDK_ACTION_COPY);
	g_signal_connect(drop_target, "drop", G_CALLBACK (rcw_drop), cnnwin);
	gtk_widget_add_controller(GTK_WIDGET(notebook), (GtkEventController*)drop_target);

	cnnwin->priv->view_mode = SCROLLED_WINDOW_MODE;
	cnnwin->priv->toolbar = toolbar;
	cnnwin->priv->grid = grid;
	cnnwin->priv->notebook = notebook;
	cnnwin->priv->ss_width = width;
	cnnwin->priv->ss_height = height;
	cnnwin->priv->ss_maximized = maximize;

	/* The notebook and all its child must be realized now, or a reparent will
	 * call unrealize() and will destroy a GtkSocket */
	gtk_window_present(GTK_WINDOW(cnnwin));
	GtkWindowGroup *wingrp = gtk_window_group_new();

	gtk_window_group_add_window(wingrp, GTK_WINDOW(cnnwin));
	gtk_window_set_transient_for(GTK_WINDOW(cnnwin), NULL);

	if (maximize)
		gtk_window_maximize(GTK_WINDOW(cnnwin));


	rcw_set_toolbar_visibility(cnnwin);

	return cnnwin;
}

static gint find_monitor_at_point  (GtkWidget *widget, gint x, gint y) {
	GdkDisplay* display = gtk_widget_get_display(widget);
	GListModel *monitors = gdk_display_get_monitors (display);
    guint n_monitors = g_list_model_get_n_items (monitors);

    for (guint i = 0; i < n_monitors; i++)
    {
        g_autoptr(GdkMonitor) monitor = GDK_MONITOR (g_list_model_get_item (monitors, i));
        
        GdkRectangle geometry;
        gdk_monitor_get_geometry (monitor, &geometry);

        // Check if the point falls inside this monitor's coordinates
        if (x >= geometry.x && x < (geometry.x + geometry.width) &&  y >= geometry.y && y < (geometry.y + geometry.height)) {
            return remmina_get_monitor_num(display, monitor);
        }
    }

    return remmina_get_monitor_num(display, g_list_model_get_item (monitors, 0));
}

static void rcw_create_overlay_ftb_overlay(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);

	GtkWidget *revealer;
	RemminaConnectionWindowPriv *priv;
	GdkContentProvider* content;
	GtkDragSource* drag_source;

	priv = cnnwin->priv;


	if (priv->overlay_ftb_fr != NULL) {
		priv->overlay_ftb_fr = NULL;
	}
	if (priv->overlay_ftb_overlay != NULL) {
		gtk_overlay_remove_overlay(GTK_OVERLAY(priv->overlay), priv->overlay_ftb_overlay);
		priv->overlay_ftb_overlay = NULL;
		priv->revealer = NULL;
	}

	rcw_create_floating_toolbar(cnnwin, priv->fss_view_mode);

	priv->overlay_ftb_overlay = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	GtkWidget *handle = gtk_drawing_area_new();

	gtk_widget_set_size_request(handle, 4, 4);
	gtk_widget_set_name(handle, "ftb-handle");

	revealer = gtk_revealer_new();

	if (remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM_LEFT || 
		remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_TOP_LEFT) {
		gtk_widget_set_halign(GTK_WIDGET(priv->overlay_ftb_overlay), GTK_ALIGN_START);
	}
	else if (remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM_RIGHT || 
		remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_TOP_RIGHT) {
		gtk_widget_set_halign(GTK_WIDGET(priv->overlay_ftb_overlay), GTK_ALIGN_END);
	}
	else{
		gtk_widget_set_halign(GTK_WIDGET(priv->overlay_ftb_overlay), GTK_ALIGN_CENTER);
	}

	if (remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM || 
		remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM_RIGHT || 
		remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM_LEFT) {
		gtk_box_append(GTK_BOX(vbox), handle);
		gtk_box_append(GTK_BOX(vbox), revealer);
		gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP);
		gtk_widget_set_valign(GTK_WIDGET(priv->overlay_ftb_overlay), GTK_ALIGN_END);
	} else {
		gtk_box_append(GTK_BOX(vbox), revealer);
		gtk_box_append(GTK_BOX(vbox), handle);
		gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
		gtk_widget_set_valign(GTK_WIDGET(priv->overlay_ftb_overlay), GTK_ALIGN_START);
	}


	gtk_revealer_set_child(GTK_REVEALER(revealer), priv->floating_toolbar_widget);
	gtk_widget_set_halign(GTK_WIDGET(revealer), GTK_ALIGN_CENTER);
	gtk_widget_set_valign(GTK_WIDGET(revealer), GTK_ALIGN_START);

	priv->revealer = revealer;

	GtkWidget *fr;

	fr = gtk_frame_new(NULL);
	gtk_widget_set_name(fr,"floating_toolbar");
	priv->overlay_ftb_fr = fr;
	gtk_box_append(GTK_BOX(priv->overlay_ftb_overlay), fr);
	gtk_frame_set_child(GTK_FRAME(fr), vbox);

	if (remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM || 
		remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM_RIGHT || 
		remmina_pref.floating_toolbar_placement == FLOATING_TOOLBAR_PLACEMENT_BOTTOM_LEFT)
		gtk_widget_set_name(fr, "ftbbox-lower");
	else
		gtk_widget_set_name(fr, "ftbbox-upper");

	gtk_overlay_add_overlay(GTK_OVERLAY(priv->overlay), priv->overlay_ftb_overlay);

	rcw_floating_toolbar_show(cnnwin, TRUE);

	GtkEventControllerMotion* motion_event_controller = (GtkEventControllerMotion*)gtk_event_controller_motion_new();
	gtk_widget_add_controller(GTK_WIDGET(priv->overlay_ftb_overlay), (GtkEventController*)motion_event_controller);

	GtkEventControllerScroll* scroll_event_controller = (GtkEventControllerScroll*)gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
	gtk_widget_add_controller(GTK_WIDGET(priv->overlay_ftb_overlay), (GtkEventController*)scroll_event_controller);

	g_signal_connect(motion_event_controller, "enter", G_CALLBACK(rcw_floating_toolbar_on_enter), cnnwin);
	g_signal_connect(motion_event_controller, "leave", G_CALLBACK(rcw_floating_toolbar_on_leave), cnnwin);
	g_signal_connect(scroll_event_controller, "scroll", G_CALLBACK(rcw_floating_toolbar_on_scroll), cnnwin);

	if (remmina_pref.fullscreen_toolbar_visibility == FLOATING_TOOLBAR_VISIBILITY_DISABLE)
		/* toolbar in fullscreenmode disabled, hide everything */
		gtk_widget_set_visible(fr, FALSE);


	drag_source = gtk_drag_source_new();

	content = gdk_content_provider_new_typed(G_TYPE_OBJECT, cnnwin->priv->floating_toolbar_widget);
	gtk_drag_source_set_content(drag_source, content);
	g_object_unref(content);
	gtk_widget_add_controller(GTK_WIDGET(cnnwin->priv->floating_toolbar_widget), (GtkEventController*)drag_source);
}


static gboolean rcw_ftb_drag_drop(GtkDropTarget *target, const GValue  *value, double x, double y, gpointer user_data)
{
	TRACE_CALL(__func__);
	gint width, height;
	gint new_floating_toolbar_placement;
	RemminaConnectionObject *cnnobj;
	RemminaConnectionWindow *cnnwin = (RemminaConnectionWindow *)user_data;


	GtkWidget* widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target));
	gint wa_width = gtk_widget_get_width(widget);
	gint wa_height = gtk_widget_get_height(widget);


	width = gtk_widget_get_width(GTK_WIDGET(cnnwin));
	height = gtk_widget_get_height(GTK_WIDGET(cnnwin));

	if (y >= height / 2 && x < width / 3) {
		new_floating_toolbar_placement = FLOATING_TOOLBAR_PLACEMENT_BOTTOM_LEFT;
	} else if (y >= height / 2 && x > (2*(width / 3))) {
		new_floating_toolbar_placement = FLOATING_TOOLBAR_PLACEMENT_BOTTOM_RIGHT;
	} else if (y < height / 2 && x > (2*(width / 3))) {
		new_floating_toolbar_placement = FLOATING_TOOLBAR_PLACEMENT_TOP_RIGHT;
	} else if (y < height / 2 && x  < width / 3) {
		new_floating_toolbar_placement = FLOATING_TOOLBAR_PLACEMENT_TOP_LEFT;
	} else if (y >= height /2) {
		new_floating_toolbar_placement = FLOATING_TOOLBAR_PLACEMENT_BOTTOM;
	} else {
		new_floating_toolbar_placement = FLOATING_TOOLBAR_PLACEMENT_TOP;
	}


	if (new_floating_toolbar_placement != remmina_pref.floating_toolbar_placement) {
		/* Destroy and recreate the FTB */
		remmina_pref.floating_toolbar_placement = new_floating_toolbar_placement;
		remmina_pref_save();
		rcw_create_overlay_ftb_overlay(cnnwin);
		cnnobj = rcw_get_visible_cnnobj(cnnwin);
		if (cnnobj) {
			rco_update_toolbar(cnnobj);
		}
	}
	return TRUE;
}


RemminaConnectionWindow *rcw_create_fullscreen(GtkWindow *old, gint view_mode)
{
	TRACE_CALL(__func__);
	RemminaConnectionWindow *cnnwin;
	GtkNotebook *notebook;
	GtkDropTarget *drop_target;

	GdkMonitor *old_monitor = NULL;
	GdkDisplay *old_display;
	GdkSurface *old_window;

	gint full_screen_target_monitor;

	full_screen_target_monitor = FULL_SCREEN_TARGET_MONITOR_UNDEFINED;
	if (old) {
		old_window = gtk_native_get_surface(gtk_widget_get_native(GTK_WIDGET(old)));
		old_display = gtk_widget_get_display(GTK_WIDGET(old));
		old_monitor = gdk_display_get_monitor_at_surface(old_display, old_window);

	}
	if (full_screen_target_monitor == 0){
		full_screen_target_monitor = FULL_SCREEN_TARGET_MONITOR_ZERO;
	}
	cnnwin = rcw_new(TRUE, old_monitor);
	gtk_widget_set_name(GTK_WIDGET(cnnwin), "remmina-connection-window-fullscreen");
	gtk_widget_realize(GTK_WIDGET(cnnwin));
		g_signal_connect(G_OBJECT(gtk_native_get_surface(GTK_NATIVE(cnnwin))), "notify", G_CALLBACK(rcw_property_notification_check), cnnwin);

	if (!view_mode)
		view_mode = VIEWPORT_FULLSCREEN_MODE;

	notebook = rcw_create_notebook(cnnwin);

	cnnwin->priv->overlay = gtk_overlay_new();
	gtk_window_set_child(GTK_WINDOW(cnnwin), cnnwin->priv->overlay);
	gtk_overlay_set_child(GTK_OVERLAY(cnnwin->priv->overlay), GTK_WIDGET(notebook));

	cnnwin->priv->notebook = notebook;
	cnnwin->priv->view_mode = view_mode;
	cnnwin->priv->fss_view_mode = view_mode;

	/* Create the floating toolbar */
	rcw_create_overlay_ftb_overlay(cnnwin);

	drop_target = gtk_drop_target_new(G_TYPE_OBJECT, GDK_ACTION_COPY);
	g_signal_connect(drop_target, "drop", G_CALLBACK (rcw_ftb_drag_drop), cnnwin);
	gtk_widget_add_controller(GTK_WIDGET(notebook), (GtkEventController*)drop_target);
	
	return cnnwin;
}

static gboolean rcw_hostkey_func(RemminaProtocolWidget *gp, guint keyval, gboolean release)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = gp->cnnobj;
	RemminaConnectionWindowPriv *priv = cnnobj->cnnwin->priv;
	const RemminaProtocolFeature *feature;
	gint i;

	if (release) {
		if (remmina_pref.hostkey && keyval == remmina_pref.hostkey) {
			priv->hostkey_activated = FALSE;
			if (priv->hostkey_used)
				/* hostkey pressed + something else */
				return TRUE;
		}
		/* If hostkey is released without pressing other keys, we should execute the
		 * shortcut key which is the same as hostkey. Be default, this is grab/ungrab
		 * keyboard */
		else if (priv->hostkey_activated) {
			/* Trap all key releases when hostkey is pressed */
			/* hostkey pressed + something else */
			return TRUE;
		} else {
			/* Any key pressed, no hostkey */
			return FALSE;
		}
	} else if (remmina_pref.hostkey && keyval == remmina_pref.hostkey) {
		/** @todo Add callback for hostname transparent overlay #832 */
		priv->hostkey_activated = TRUE;
		priv->hostkey_used = FALSE;
		return TRUE;
	} else if (!priv->hostkey_activated) {
		/* Any key pressed, no hostkey */
		return FALSE;
	}

	priv->hostkey_used = TRUE;
	keyval = gdk_keyval_to_lower(keyval);
	if (keyval == GDK_KEY_Up || keyval == GDK_KEY_Down
	    || keyval == GDK_KEY_Left || keyval == GDK_KEY_Right) {
		GtkAdjustment *adjust;
		int pos;

		if (cnnobj->connected && GTK_IS_SCROLLED_WINDOW(cnnobj->scrolled_container)) {
			if (keyval == GDK_KEY_Up || keyval == GDK_KEY_Down)
				adjust = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(cnnobj->scrolled_container));
			else
				adjust = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(cnnobj->scrolled_container));

			if (keyval == GDK_KEY_Up || keyval == GDK_KEY_Left)
				pos = 0;
			else
				pos = gtk_adjustment_get_upper(adjust);

			gtk_adjustment_set_value(adjust, pos);
			if (keyval == GDK_KEY_Up || keyval == GDK_KEY_Down)
				gtk_scrolled_window_set_vadjustment(GTK_SCROLLED_WINDOW(cnnobj->scrolled_container), adjust);
			else
				gtk_scrolled_window_set_hadjustment(GTK_SCROLLED_WINDOW(cnnobj->scrolled_container), adjust);
		} else if (REMMINA_IS_SCROLLED_VIEWPORT(cnnobj->scrolled_container)) {
			RemminaScrolledViewport *gsv;
			GtkWidget *child;
			GdkSurface *gsvsurf;
			gint sz;
			GtkAdjustment *adj;
			gdouble value;

			gsv = REMMINA_SCROLLED_VIEWPORT(cnnobj->scrolled_container);
			child = gtk_widget_get_first_child(GTK_WIDGET(gsv));
			if (!GTK_IS_VIEWPORT(child))
				return FALSE;

			GtkNative* native = gtk_widget_get_native(GTK_WIDGET(gsv));
			if (!native) {
				return FALSE;
			}
			GdkSurface *surface = gtk_native_get_surface(native);
			gsvsurf = surface;
			if (!gsvsurf) {
				return FALSE;
			}

			if (keyval == GDK_KEY_Up || keyval == GDK_KEY_Down) {
				sz = gdk_surface_get_height(gsvsurf) + 2; // Add 2px of black scroll border
				adj = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(child));
			} else {
				sz = gdk_surface_get_width(gsvsurf) + 2; // Add 2px of black scroll border
				adj = gtk_scrollable_get_hadjustment(GTK_SCROLLABLE(child));
			}

			if (keyval == GDK_KEY_Up || keyval == GDK_KEY_Left)
				value = 0;
			else
				value = gtk_adjustment_get_upper(GTK_ADJUSTMENT(adj)) - (gdouble)sz + 2.0;

			gtk_adjustment_set_value(GTK_ADJUSTMENT(adj), value);
		}
	}

	if (keyval == remmina_pref.shortcutkey_fullscreen && !extrahardening) {
		switch (priv->view_mode) {
		case SCROLLED_WINDOW_MODE:
			rcw_switch_viewmode(cnnobj->cnnwin, priv->fss_view_mode);
			break;
		case SCROLLED_FULLSCREEN_MODE:
		case VIEWPORT_FULLSCREEN_MODE:
			rcw_switch_viewmode(cnnobj->cnnwin, SCROLLED_WINDOW_MODE);
			rcw_create_widget_areas(cnnobj);
			break;
		default:
			break;
		}
	} else if (keyval == remmina_pref.shortcutkey_autofit && !extrahardening) {
		if (priv->toolitem_autofit && gtk_widget_is_sensitive(GTK_WIDGET(priv->toolitem_autofit)))
			rcw_toolbar_autofit(GTK_WIDGET(gp), cnnobj->cnnwin);
	} else if (keyval == remmina_pref.shortcutkey_nexttab && !extrahardening) {
		i = gtk_notebook_get_current_page(GTK_NOTEBOOK(priv->notebook)) + 1;
		if (i >= gtk_notebook_get_n_pages(GTK_NOTEBOOK(priv->notebook)))
			i = 0;
		gtk_notebook_set_current_page(GTK_NOTEBOOK(priv->notebook), i);
	} else if (keyval == remmina_pref.shortcutkey_prevtab && !extrahardening) {
		i = gtk_notebook_get_current_page(GTK_NOTEBOOK(priv->notebook)) - 1;
		if (i < 0)
			i = gtk_notebook_get_n_pages(GTK_NOTEBOOK(priv->notebook)) - 1;
		gtk_notebook_set_current_page(GTK_NOTEBOOK(priv->notebook), i);
	} else if (keyval == remmina_pref.shortcutkey_clipboard && !extrahardening) {
		if (remmina_protocol_widget_plugin_receives_keystrokes(REMMINA_PROTOCOL_WIDGET(cnnobj->proto))) {
			remmina_protocol_widget_send_clipboard(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), NULL);
		}
	} else if (keyval == remmina_pref.shortcutkey_scale && !extrahardening) {
		if (gtk_widget_is_sensitive(GTK_WIDGET(priv->toolitem_scale))) {
			gtk_toggle_button_set_active(
				GTK_TOGGLE_BUTTON(priv->toolitem_scale),
				!gtk_toggle_button_get_active(
					GTK_TOGGLE_BUTTON(
						priv->toolitem_scale)));
		}
	} else if (keyval == remmina_pref.shortcutkey_grab && !extrahardening) {
		gtk_toggle_button_set_active(
			GTK_TOGGLE_BUTTON(priv->toolitem_grab),
			!gtk_toggle_button_get_active(
				GTK_TOGGLE_BUTTON(
					priv->toolitem_grab)));
	} else if (keyval == remmina_pref.shortcutkey_invert_scroll && !extrahardening) {
		if (priv->toolitem_invert_scroll && gtk_widget_is_sensitive(GTK_WIDGET(priv->toolitem_invert_scroll))) {
			gtk_toggle_button_set_active(
				GTK_TOGGLE_BUTTON(priv->toolitem_invert_scroll),
				!gtk_toggle_button_get_active(
					GTK_TOGGLE_BUTTON(
						priv->toolitem_invert_scroll)));
		}
	} else if (keyval == remmina_pref.shortcutkey_minimize && !extrahardening) {
		rcw_toolbar_minimize(GTK_WIDGET(gp),
				     cnnobj->cnnwin);
	} else if (keyval == remmina_pref.shortcutkey_viewonly && !extrahardening) {
		remmina_file_set_int(cnnobj->remmina_file, "viewonly",
				     (remmina_file_get_int(cnnobj->remmina_file, "viewonly", 0)
				      == 0) ? 1 : 0);
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cnnobj->cnnwin->priv->toolitem_viewonly),
					remmina_file_get_int(cnnobj->remmina_file, "viewonly", 0));
	} else if (keyval == remmina_pref.shortcutkey_screenshot && !extrahardening) {
		rcw_toolbar_screenshot(GTK_WIDGET(gp),
				       cnnobj->cnnwin);
	} else if (keyval == remmina_pref.shortcutkey_disconnect && !extrahardening) {
		rco_disconnect_current_page(cnnobj);
	} else if (keyval == remmina_pref.shortcutkey_toolbar && !extrahardening) {
		if (priv->view_mode == SCROLLED_WINDOW_MODE) {
			remmina_pref.hide_connection_toolbar =
				!remmina_pref.hide_connection_toolbar;
			rcw_set_toolbar_visibility(cnnobj->cnnwin);
		}
	} else {
		for (feature =
			     remmina_protocol_widget_get_features(
				     REMMINA_PROTOCOL_WIDGET(
					     cnnobj->proto));
		     feature && feature->type;
		     feature++) {
			if (feature->type
			    == REMMINA_PROTOCOL_FEATURE_TYPE_TOOL
			    && GPOINTER_TO_UINT(
				    feature->opt3)
			    == keyval) {
				remmina_protocol_widget_call_feature_by_ref(
					REMMINA_PROTOCOL_WIDGET(
						cnnobj->proto),
					feature);
				break;
			}
		}
	}
	/* If a keypress makes the current cnnobj to move to another window,
	 * priv is now invalid. So we can no longer use priv here */
	cnnobj->cnnwin->priv->hostkey_activated = FALSE;

	/* Trap all keypresses when hostkey is pressed */
	return TRUE;
}

static RemminaConnectionWindow *rcw_find(RemminaFile *remminafile)
{
	TRACE_CALL(__func__);
	const gchar *tag;

	switch (remmina_pref.tab_mode) {
	case REMMINA_TAB_BY_GROUP:
		tag = remmina_file_get_string(remminafile, "group");
		break;
	case REMMINA_TAB_BY_PROTOCOL:
		tag = remmina_file_get_string(remminafile, "protocol");
		break;
	case REMMINA_TAB_ALL:
		tag = NULL;
		break;
	case REMMINA_TAB_NONE:
	default:
		return NULL;
	}
	return RCW(remmina_widget_pool_find(REMMINA_TYPE_CONNECTION_WINDOW, tag));
}

static gboolean rcw_delayed_window_present(gpointer user_data)
{
	RemminaConnectionWindow *cnnwin = (RemminaConnectionWindow *)user_data;

	if (cnnwin) {
		gtk_window_present_with_time(GTK_WINDOW(cnnwin), (guint32)(g_get_monotonic_time() / 1000));
		if (cnnwin->priv->multi_mon) {
			rcw_show_widget_areas(cnnwin);
		}
		rcw_grab_focus(cnnwin);
	}
	cnnwin->priv->dwp_eventsourceid = 0;
	return G_SOURCE_REMOVE;
}

static void rco_on_connect(RemminaProtocolWidget *gp, RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);

	REMMINA_DEBUG("Connect signal emitted");
	GSimpleActionGroup *actions;
	/* This signal handler is called by a plugin when it’s correctly connected
	 * (and authenticated) */

	cnnobj->connected = TRUE;

	remmina_protocol_widget_set_hostkey_func(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
						 (RemminaHostkeyFunc)rcw_hostkey_func);

	/** Remember recent list for quick connect, and save the current date
	 * in the last_used field.
	 */
	if (remmina_file_get_filename(cnnobj->remmina_file) == NULL)
		remmina_pref_add_recent(remmina_file_get_string(cnnobj->remmina_file, "protocol"),
					remmina_file_get_string(cnnobj->remmina_file, "server"));
	REMMINA_DEBUG("We save the last successful connection date");
	remmina_file_state_last_success(cnnobj->remmina_file);

	REMMINA_DEBUG("Saving credentials");
	/* Save credentials */
	remmina_file_save(cnnobj->remmina_file);

	if (cnnobj->cnnwin->priv->floating_toolbar_widget)
		gtk_widget_set_visible(cnnobj->cnnwin->priv->floating_toolbar_widget, TRUE);

	actions = g_simple_action_group_new();	
	g_action_map_add_action_entries(G_ACTION_MAP(actions), rcw_actions, G_N_ELEMENTS(rcw_actions), cnnobj);
	gtk_widget_insert_action_group(GTK_WIDGET(cnnobj->cnnwin), "rcw", G_ACTION_GROUP(actions));
	rcw_create_toolbar_actions(actions, cnnobj->cnnwin);
	rcw_create_toolbar_connection_menu(actions, cnnobj->cnnwin);
	cnnobj->action_group = actions;

	rco_update_toolbar(cnnobj);

	rcw_keyboard_grab_request(cnnobj, TRUE);

	REMMINA_DEBUG("Trying to present the window");
	/* Try to present window */
	cnnobj->cnnwin->priv->dwp_eventsourceid = g_timeout_add(200, rcw_delayed_window_present, (gpointer)cnnobj->cnnwin);
	// Initialize multi-monitor mode if enabled in profile
	if (cnnobj && remmina_protocol_widget_get_multimon(REMMINA_PROTOCOL_WIDGET(cnnobj->proto)) >= 1) {
		cnnobj->cnnwin->priv->multi_mon = TRUE;
		if (cnnobj->cnnwin->priv->multimon_areas == NULL) {
			rcw_create_widget_areas(cnnobj);
		}
		rcw_show_widget_areas(cnnobj->cnnwin);
		rco_change_scalemode(cnnobj, TRUE, FALSE);
		remmina_protocol_widget_call_feature_by_type(REMMINA_PROTOCOL_WIDGET(cnnobj->proto),
				REMMINA_PROTOCOL_FEATURE_TYPE_MULTIMON, 0);
		rco_update_toolbar(cnnobj);
	} else {
		rcw_show_widget_areas(cnnobj->cnnwin);
	}
}


static void cb_lasterror_confirmed(void *cbdata, int btn)
{
	TRACE_CALL(__func__);
	rco_closewin((RemminaProtocolWidget *)cbdata);
}

static void rco_on_disconnect(RemminaProtocolWidget *gp, gpointer data)
{
	TRACE_CALL(__func__);
	if (!gp || !gp->cnnobj)
		return;
	RemminaConnectionObject *cnnobj = gp->cnnobj;
	if (!cnnobj->cnnwin || !cnnobj->cnnwin->priv)
		return;
	RemminaConnectionWindowPriv *priv = cnnobj->cnnwin->priv;
	GtkWidget *pparent;
	gboolean is_visible_tab;

	REMMINA_DEBUG("Disconnect signal received on RemminaProtocolWidget");
	/* Detach the protocol widget from the notebook now, or we risk that a
	 * window delete will destroy cnnobj->proto before we complete disconnection.
	 */
	pparent = gtk_widget_get_parent(cnnobj->proto);
	if (pparent != NULL) {
		g_object_ref(cnnobj->proto);
		gtk_widget_unparent(cnnobj->proto);
	}

	is_visible_tab = (rcw_get_visible_cnnobj(cnnobj->cnnwin) == cnnobj);

	if (is_visible_tab) {
		rcw_kp_ungrab(cnnobj->cnnwin);
	}

	cnnobj->connected = FALSE;

	if (remmina_pref.save_view_mode) {
		if (cnnobj->cnnwin) {
			remmina_file_set_int(cnnobj->remmina_file, "viewmode", cnnobj->cnnwin->priv->view_mode);
		}
		remmina_file_save(cnnobj->remmina_file);
	}

	if (is_visible_tab && priv->toolitem_grab) {
		gtk_toggle_button_set_active(
			GTK_TOGGLE_BUTTON(priv->toolitem_grab),
			FALSE);
	}

	if (remmina_protocol_widget_has_error(gp)) {
		/* We cannot close window immediately, but we must show a message panel */
		RemminaMessagePanel *mp;
		/* Destroy scrolled_container (and viewport) and all its children the plugin created
		 * on it, so they will not receive GUI signals */
		if (cnnobj->scrolled_container) {
			gtk_widget_unparent(cnnobj->scrolled_container);
			//g_object_unref(cnnobj->scrolled_container);
			cnnobj->scrolled_container = NULL;
		}
		cnnobj->viewport = NULL;
		mp = remmina_message_panel_new();
		remmina_message_panel_setup_message(mp, remmina_protocol_widget_get_error_message(gp), cb_lasterror_confirmed, gp);
		rco_show_message_panel(gp->cnnobj, mp);
		REMMINA_DEBUG("Could not disconnect");
	} else {
		rco_closewin(gp);
		REMMINA_DEBUG("Disconnected");
	}
}

static void rco_on_desktop_resize(RemminaProtocolWidget *gp, gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = gp->cnnobj;

	if (cnnobj && cnnobj->cnnwin && cnnobj->cnnwin->priv->view_mode != SCROLLED_WINDOW_MODE)
		rco_check_resize(cnnobj);
}

static void rco_on_update_align(RemminaProtocolWidget *gp, gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = gp->cnnobj;

	remmina_protocol_widget_update_alignment(cnnobj);
}

static void rco_on_lock_dynres(RemminaProtocolWidget *gp, gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = gp->cnnobj;

	cnnobj->dynres_unlocked = FALSE;
	rco_update_toolbar(cnnobj);
}

static void rco_on_unlock_dynres(RemminaProtocolWidget *gp, gpointer data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = gp->cnnobj;

	cnnobj->dynres_unlocked = TRUE;
	rco_update_toolbar(cnnobj);
}

gboolean rcw_open_from_filename(const gchar *filename)
{
	TRACE_CALL(__func__);
	RemminaFile *remminafile;
	GtkAlertDialog *dialog;

	remminafile = remmina_file_manager_load_file(filename);
	if (remminafile) {
		if (remmina_file_get_int (remminafile, "profile-lock", FALSE)
				&& remmina_unlock_new(remmina_main_get_window()) == 0) {
			remmina_file_free(remminafile);
			return FALSE;
		}
		rcw_open_from_file(remminafile);
		return TRUE;
	} else {
		dialog = gtk_alert_dialog_new(_("The file “%s” is corrupted, unreadable, or could not be found."), filename);
		gtk_alert_dialog_set_modal(GTK_ALERT_DIALOG(dialog), TRUE);
		gtk_alert_dialog_show(GTK_ALERT_DIALOG(dialog), NULL);
		g_object_unref(dialog);
		return FALSE;
	}
}

static gboolean open_connection_last_stage(gpointer user_data)
{
	RemminaProtocolWidget *gp = (RemminaProtocolWidget *)user_data;

	/* Now we have an allocated size for our RemminaProtocolWidget. We can proceed with the connection */
	remmina_protocol_widget_update_remote_resolution(gp);
	remmina_protocol_widget_open_connection(gp);
	rco_check_resize(gp->cnnobj);

	return FALSE;
}



void rcw_open_from_file(RemminaFile *remminafile)
{
	TRACE_CALL(__func__);
	rcw_open_from_file_full(remminafile, NULL, NULL, NULL);
}


/**
 * @brief These define the response id's of the
 *	  gtksocket-is-not-available-warning-dialog buttons.
 */
enum GTKSOCKET_NOT_AVAIL_RESPONSE_TYPE {
	GTKSOCKET_NOT_AVAIL_RESPONSE_OPEN_BROWSER = 0,
	GTKSOCKET_NOT_AVAIL_RESPONSE_NUM
};

/**
 * @brief Gets called if the user interacts with the
 *	  gtksocket-is-not-available-warning-dialog
 */
static void rcw_gtksocket_not_available_dialog_response(GObject *gobject, GAsyncResult *result, gpointer user_data)
{
	TRACE_CALL(__func__);

	GError *error = NULL;
	RemminaConnectionObject* cnnobj = (RemminaConnectionObject*)user_data;
	int button = gtk_alert_dialog_choose_finish (GTK_ALERT_DIALOG(gobject), result, &error);
	if (error) {
		g_error_free(error);
		return;
	}

	if (button == 1) {
		gtk_show_uri(NULL, _("https://gitlab.com/Remmina/Remmina/-/wikis/GtkSocket-feature-is-not-available-in-a-Wayland-session"), GDK_CURRENT_TIME);
	}

	// Close the current page since it's useless without GtkSocket.
	// The user would need to manually click the close button.
	if (cnnobj) rco_disconnect_current_page(cnnobj);

}

GtkWidget *rcw_open_from_file_full(RemminaFile *remminafile, GCallback disconnect_cb, gpointer data, guint *handler)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj;

	gint ret;
	GtkAlertDialog *dialog;
	GtkWidget *newpage;
	gint width, height;
	gboolean maximize;
	gint view_mode;
	const gchar *msg;
	RemminaScaleMode scalemode;

	if (disconnect_cb) {
		g_print("disconnect_cb is deprecated inside rcw_open_from_file_full() and should be null\n");
		return NULL;
	}

	if (!remminafile) {
		return NULL;
	}


	/* Create the RemminaConnectionObject */
	cnnobj = g_new0(RemminaConnectionObject, 1);
	cnnobj->remmina_file = remminafile;

	/* Create the RemminaProtocolWidget */
	cnnobj->proto = remmina_protocol_widget_new();
	gtk_widget_set_hexpand(cnnobj->proto, TRUE);
	gtk_widget_set_vexpand(cnnobj->proto, TRUE);
	remmina_protocol_widget_setup((RemminaProtocolWidget *)cnnobj->proto, remminafile, cnnobj);
	if (remmina_protocol_widget_has_error((RemminaProtocolWidget *)cnnobj->proto)) {
		GtkWindow *wparent;
		wparent = remmina_main_get_window();
		msg = remmina_protocol_widget_get_error_message((RemminaProtocolWidget *)cnnobj->proto);
		dialog = gtk_alert_dialog_new(_("%s"), msg);
		gtk_alert_dialog_show(GTK_ALERT_DIALOG(dialog), wparent);
		g_object_unref(dialog);
		// proto was never added to the widget tree, so we just unref it here.
		g_object_unref(cnnobj->proto);
		cnnobj->proto = NULL;
		g_free(cnnobj);
		return NULL;
	}



	/* Set a name for the widget, for CSS selector */
	gtk_widget_set_name(GTK_WIDGET(cnnobj->proto), "remmina-protocol-widget");

	gtk_widget_set_halign(GTK_WIDGET(cnnobj->proto), GTK_ALIGN_FILL);
	gtk_widget_set_valign(GTK_WIDGET(cnnobj->proto), GTK_ALIGN_FILL);

	if (data)
		g_object_set_data(G_OBJECT(cnnobj->proto), "user-data", data);

	if (!remmina_pref.save_view_mode) {
		remmina_file_set_int(cnnobj->remmina_file, "viewmode", remmina_pref.default_mode);
	}
	view_mode = remmina_file_get_int(cnnobj->remmina_file, "viewmode", remmina_pref.default_mode);
	if (kioskmode)
		view_mode = VIEWPORT_FULLSCREEN_MODE;
	gint ismultimon = remmina_file_get_int(cnnobj->remmina_file, "multimon", 0);

	if (ismultimon)
		view_mode = VIEWPORT_FULLSCREEN_MODE;

	if (fullscreen)
		view_mode = VIEWPORT_FULLSCREEN_MODE;

	if (remmina_pref.start_fullscreen){
		view_mode = VIEWPORT_FULLSCREEN_MODE;
	}

	/* Create the viewport to make the RemminaProtocolWidget scrollable */
	cnnobj->viewport = gtk_viewport_new(NULL, NULL);
	gtk_widget_set_name(cnnobj->viewport, "remmina-cw-viewport");
	gtk_widget_set_visible(cnnobj->viewport, TRUE);
	//gtk_container_set_border_width(GTK_CONTAINER(cnnobj->viewport), 0);
	//gtk_viewport_set_shadow_type(GTK_VIEWPORT(cnnobj->viewport), GTK_SHADOW_NONE);

	/* Create the scrolled container */
	scalemode = get_current_allowed_scale_mode(cnnobj, NULL, NULL);
	cnnobj->scrolled_container = rco_create_scrolled_container(scalemode, view_mode);
    remmina_protocol_widget_set_current_scale_mode(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), scalemode);

	if (GTK_IS_SCROLLED_WINDOW(cnnobj->scrolled_container)){
		gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(cnnobj->scrolled_container), cnnobj->viewport);
	}
	else{
		gtk_box_append(GTK_BOX(cnnobj->scrolled_container), cnnobj->viewport);
	}
	
	/* Determine whether the plugin can scale or not. If the plugin can scale and we do
	 * not want to expand, then we add a GtkAspectFrame to maintain aspect ratio during scaling */
	cnnobj->plugin_can_scale = remmina_plugin_manager_query_feature_by_type(REMMINA_PLUGIN_TYPE_PROTOCOL,
										remmina_file_get_string(remminafile, "protocol"),
										REMMINA_PROTOCOL_FEATURE_TYPE_SCALE);

	cnnobj->aspectframe = NULL;
	gtk_viewport_set_child(GTK_VIEWPORT(cnnobj->viewport), cnnobj->proto);

	/* Determine whether this connection will be put on a new window
	 * or in an existing one */
	cnnobj->cnnwin = rcw_find(remminafile);
	if (!cnnobj->cnnwin) {
		/* Connection goes on a new toplevel window */
		switch (view_mode) {
		case SCROLLED_FULLSCREEN_MODE:
		case VIEWPORT_FULLSCREEN_MODE:
			cnnobj->cnnwin = rcw_create_fullscreen(NULL, view_mode);
			rcw_update_tag(cnnobj->cnnwin, cnnobj);
			newpage = rcw_append_new_page(cnnobj->cnnwin, cnnobj);
			gtk_window_present(GTK_WINDOW(cnnobj->cnnwin));
			nb_set_current_page(cnnobj->cnnwin->priv->notebook, newpage);
			GtkWindowGroup *wingrp = gtk_window_group_new();
			gtk_window_group_add_window(wingrp, GTK_WINDOW(cnnobj->cnnwin));
			gtk_window_set_transient_for(GTK_WINDOW(cnnobj->cnnwin), NULL);
			break;
		case SCROLLED_WINDOW_MODE:
		default:
			width = remmina_file_get_int(cnnobj->remmina_file, "window_width", 640);
			height = remmina_file_get_int(cnnobj->remmina_file, "window_height", 480);
			maximize = remmina_file_get_int(cnnobj->remmina_file, "window_maximize", FALSE) ? TRUE : FALSE;
			cnnobj->cnnwin = rcw_create_scrolled(width, height, maximize);
			rcw_update_tag(cnnobj->cnnwin, cnnobj);
			newpage = rcw_append_new_page(cnnobj->cnnwin, cnnobj);
			gtk_window_present(GTK_WINDOW(cnnobj->cnnwin));
			nb_set_current_page(cnnobj->cnnwin->priv->notebook, newpage);
			break;
		}
		
	} else {
		newpage = rcw_append_new_page(cnnobj->cnnwin, cnnobj);
		gtk_window_present(GTK_WINDOW(cnnobj->cnnwin));
		nb_set_current_page(cnnobj->cnnwin->priv->notebook, newpage);
	}
	if (view_mode == VIEWPORT_FULLSCREEN_MODE && ismultimon) {
	        rcw_create_widget_areas(cnnobj);
	}

	// Do not call remmina_protocol_widget_update_alignment(cnnobj); here or cnnobj->proto will not fill its parent size
	// and remmina_protocol_widget_update_remote_resolution() cannot autodetect available space

	GtkEventControllerMotion* motion_event_controller = (GtkEventControllerMotion*)gtk_event_controller_motion_new();
	gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(motion_event_controller), GTK_PHASE_CAPTURE);
	gtk_widget_add_controller(GTK_WIDGET(cnnobj->proto), GTK_EVENT_CONTROLLER(motion_event_controller));


	g_signal_connect(G_OBJECT(cnnobj->proto), "connect", G_CALLBACK(rco_on_connect), cnnobj);
	g_signal_connect(G_OBJECT(cnnobj->proto), "disconnect", G_CALLBACK(rco_on_disconnect), NULL);
	g_signal_connect(G_OBJECT(cnnobj->proto), "desktop-resize", G_CALLBACK(rco_on_desktop_resize), NULL);
	g_signal_connect(G_OBJECT(cnnobj->proto), "update-align", G_CALLBACK(rco_on_update_align), NULL);
	g_signal_connect(G_OBJECT(cnnobj->proto), "lock-dynres", G_CALLBACK(rco_on_lock_dynres), NULL);
	g_signal_connect(G_OBJECT(cnnobj->proto), "unlock-dynres", G_CALLBACK(rco_on_unlock_dynres), NULL);
	g_signal_connect(motion_event_controller, "enter", G_CALLBACK(rco_enter_protocol_widget), cnnobj);
	g_signal_connect(motion_event_controller, "leave", G_CALLBACK(rco_leave_protocol_widget), cnnobj);


	/* If it is a GtkSocket plugin and X11 is not available, we inform the
	 * user and close the connection */
	ret = remmina_plugin_manager_query_feature_by_type(REMMINA_PLUGIN_TYPE_PROTOCOL,
							   remmina_file_get_string(remminafile, "protocol"),
							   REMMINA_PROTOCOL_FEATURE_TYPE_GTKSOCKET);
	if (ret) {
		gchar *title = _("Warning: This plugin requires GtkSocket, but this "
				 "feature is unavailable in a Wayland session or with GTK4.");

		gchar *err_msg =
			// TRANSLATORS: This should be a link to the Remmina wiki page:
			// 'GtkSocket feature is not available'.
			_("Plugins relying on GtkSocket can't run in a "
			  "Wayland session.\nFor more info and a possible "
			  "workaround, please visit the Remmina wiki at:\n\n"
			  "https://gitlab.com/Remmina/Remmina/-/wikis/GtkSocket-feature-is-not-available-in-a-Wayland-session");

		dialog = gtk_alert_dialog_new("%s", title);
		gtk_alert_dialog_set_modal(GTK_ALERT_DIALOG(dialog), TRUE);
		gtk_alert_dialog_set_detail(GTK_ALERT_DIALOG(dialog), err_msg);
		const char* buttons[] = {_("Cancel"), _("Open in web browser"), NULL};
		gtk_alert_dialog_set_buttons(GTK_ALERT_DIALOG(dialog), buttons);
		gtk_alert_dialog_set_cancel_button (GTK_ALERT_DIALOG(dialog), 0); 
  		gtk_alert_dialog_set_default_button (GTK_ALERT_DIALOG(dialog), 1); 

		REMMINA_CRITICAL("%s\n%s", title, err_msg);


		gtk_alert_dialog_choose(dialog, GTK_WINDOW(cnnobj->cnnwin), NULL, rcw_gtksocket_not_available_dialog_response, cnnobj);
		g_object_unref(dialog);

		return NULL;    /* Should we destroy something before returning? */
	}

	if (cnnobj->cnnwin->priv->floating_toolbar_widget)
		gtk_widget_set_visible(cnnobj->cnnwin->priv->floating_toolbar_widget, TRUE);

	if (remmina_protocol_widget_has_error((RemminaProtocolWidget *)cnnobj->proto)) {
		// Plugin init failed before connecting — display the error in the message panel
		// and leave the window open so the user can read it.
		RemminaMessagePanel *mp = remmina_message_panel_new();
		remmina_message_panel_setup_message(mp,
				remmina_protocol_widget_get_error_message((RemminaProtocolWidget *)cnnobj->proto),
				cb_lasterror_confirmed,
				cnnobj->proto);
		rco_show_message_panel(cnnobj, mp);
		return cnnobj->proto;
	}

	open_connection_last_stage(cnnobj->proto);

	return cnnobj->proto;
}

static void on_paned_initial_size_allocate(GtkWidget *widget, GdkRectangle *allocation, gpointer user_data)
{
	GtkOrientation orient = GPOINTER_TO_INT(user_data);
	gint size = (orient == GTK_ORIENTATION_VERTICAL) ? allocation->height : allocation->width;
	if (size > 0) {
		gtk_paned_set_position(GTK_PANED(widget), size / 2);
	}
	g_signal_handlers_disconnect_by_func(widget, on_paned_initial_size_allocate, user_data);
}

void rcw_split_connection_full(RemminaProtocolWidget *gp, GtkOrientation orientation, gpointer user_data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *source_cnnobj;
	RemminaConnectionObject *new_cnnobj;
	RemminaConnectionWindow *cnnwin;
	GtkWidget *page;
	GtkWidget *source_widget;
	GtkWidget *parent;
	GtkWidget *paned;
	gint pos;
	RemminaScaleMode scalemode;
	gint view_mode;

	if (!gp || !gp->cnnobj)
		return;

	source_cnnobj = gp->cnnobj;
	cnnwin = source_cnnobj->cnnwin;
	if (!cnnwin || !cnnwin->priv || !cnnwin->priv->notebook)
		return;

	page = source_cnnobj->tab_page ? source_cnnobj->tab_page : nb_find_page_by_cnnobj(cnnwin->priv->notebook, source_cnnobj);
	if (!page)
		return;

	source_widget = source_cnnobj->scrolled_container;
	if (!source_widget)
		return;

	parent = gtk_widget_get_parent(source_widget);
	if (!parent)
		return;

	new_cnnobj = g_new0(RemminaConnectionObject, 1);
	new_cnnobj->cnnwin = cnnwin;
	new_cnnobj->tab_page = page;
	new_cnnobj->remmina_file = remmina_file_dup(source_cnnobj->remmina_file);

	new_cnnobj->proto = remmina_protocol_widget_new();
	remmina_protocol_widget_setup(REMMINA_PROTOCOL_WIDGET(new_cnnobj->proto), new_cnnobj->remmina_file, new_cnnobj);

	if (remmina_protocol_widget_has_error(REMMINA_PROTOCOL_WIDGET(new_cnnobj->proto))) {
		REMMINA_WARNING("Failed to setup protocol widget for split connection");
		g_free(new_cnnobj);
		return;
	}

	gtk_widget_set_name(GTK_WIDGET(new_cnnobj->proto), "remmina-protocol-widget");
	gtk_widget_set_halign(GTK_WIDGET(new_cnnobj->proto), GTK_ALIGN_FILL);
	gtk_widget_set_valign(GTK_WIDGET(new_cnnobj->proto), GTK_ALIGN_FILL);

	if (user_data)
		g_object_set_data(G_OBJECT(new_cnnobj->proto), "user-data", user_data);

	/* Viewport */
	new_cnnobj->viewport = gtk_viewport_new(NULL, NULL);
	gtk_widget_set_name(new_cnnobj->viewport, "remmina-cw-viewport");
	gtk_widget_set_visible(new_cnnobj->viewport, TRUE);

	view_mode = SCROLLED_WINDOW_MODE;
	scalemode = get_current_allowed_scale_mode(new_cnnobj, NULL, NULL);
	new_cnnobj->scrolled_container = rco_create_scrolled_container(scalemode, view_mode);
	remmina_protocol_widget_set_current_scale_mode(REMMINA_PROTOCOL_WIDGET(new_cnnobj->proto), scalemode);

	if (GTK_IS_SCROLLED_WINDOW(new_cnnobj->scrolled_container)) {
		gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(new_cnnobj->scrolled_container), new_cnnobj->viewport);
	} else {
		gtk_box_append(GTK_BOX(new_cnnobj->scrolled_container), new_cnnobj->viewport);
	}
	new_cnnobj->plugin_can_scale = remmina_plugin_manager_query_feature_by_type(
		REMMINA_PLUGIN_TYPE_PROTOCOL,
		remmina_file_get_string(new_cnnobj->remmina_file, "protocol"),
		REMMINA_PROTOCOL_FEATURE_TYPE_SCALE);

	new_cnnobj->aspectframe = NULL;
	gtk_viewport_set_child(GTK_VIEWPORT(new_cnnobj->viewport), new_cnnobj->proto);

	paned = gtk_paned_new(orientation);
	gtk_widget_set_visible(paned, TRUE);

	// Get current size of source widget to split 50/50
	pos = (orientation == GTK_ORIENTATION_VERTICAL) ?
		gtk_widget_get_height(source_widget) / 2 :
		gtk_widget_get_width(source_widget) / 2;

	// Replace source_widget in parent with paned
	g_object_ref(source_widget);
	if (GTK_IS_BOX(parent)) {
		gtk_box_remove(GTK_BOX(parent), source_widget);
		gtk_box_append(GTK_BOX(parent), paned);
	} else if (GTK_IS_PANED(parent)) {
		if (gtk_paned_get_start_child(GTK_PANED(parent)) == source_widget) {
			gtk_paned_set_start_child(GTK_PANED(parent), paned);
		} else {
			gtk_paned_set_end_child(GTK_PANED(parent), paned);
		}
	}

	gtk_paned_set_start_child(GTK_PANED(paned), source_widget);
	g_object_unref(source_widget);

	gtk_paned_set_end_child(GTK_PANED(paned), new_cnnobj->scrolled_container);
	if (pos > 0) {
		gtk_paned_set_position(GTK_PANED(paned), pos);
	} else {
		g_signal_connect(G_OBJECT(paned), "size-allocate", G_CALLBACK(on_paned_initial_size_allocate), GINT_TO_POINTER(orientation));
	}

	GList *list = g_object_get_data(G_OBJECT(page), "cnnobj-list");
	if (!list) {
		list = g_list_append(NULL, source_cnnobj);
	}
	list = g_list_append(list, new_cnnobj);
	g_object_set_data(G_OBJECT(page), "cnnobj-list", list);

	gtk_widget_set_visible(new_cnnobj->proto, TRUE);

	GtkEventControllerMotion* motion_event_controller = (GtkEventControllerMotion*)gtk_event_controller_motion_new();
	gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(motion_event_controller), GTK_PHASE_CAPTURE);
	gtk_widget_add_controller(GTK_WIDGET(new_cnnobj->proto), GTK_EVENT_CONTROLLER(motion_event_controller));

	g_signal_connect(G_OBJECT(new_cnnobj->proto), "connect", G_CALLBACK(rco_on_connect), new_cnnobj);
	g_signal_connect(G_OBJECT(new_cnnobj->proto), "disconnect", G_CALLBACK(rco_on_disconnect), NULL);
	g_signal_connect(G_OBJECT(new_cnnobj->proto), "desktop-resize", G_CALLBACK(rco_on_desktop_resize), NULL);
	g_signal_connect(G_OBJECT(new_cnnobj->proto), "update-align", G_CALLBACK(rco_on_update_align), NULL);
	g_signal_connect(G_OBJECT(new_cnnobj->proto), "lock-dynres", G_CALLBACK(rco_on_lock_dynres), NULL);
	g_signal_connect(G_OBJECT(new_cnnobj->proto), "unlock-dynres", G_CALLBACK(rco_on_unlock_dynres), NULL);
	g_signal_connect(motion_event_controller, "enter", G_CALLBACK(rco_enter_protocol_widget), new_cnnobj);
	g_signal_connect(motion_event_controller, "leave", G_CALLBACK(rco_leave_protocol_widget), new_cnnobj);

	rcw_set_active_pane(cnnwin, new_cnnobj);

	open_connection_last_stage(new_cnnobj->proto);
}

void rcw_split_connection(RemminaProtocolWidget *gp, GtkOrientation orientation)
{
	rcw_split_connection_full(gp, orientation, NULL);
}

GtkWindow *rcw_get_gtkwindow(RemminaConnectionObject *cnnobj)
{
	return &cnnobj->cnnwin->window;
}
GtkWidget *rcw_get_gtkviewport(RemminaConnectionObject *cnnobj)
{
	return cnnobj->viewport;
}

void rcw_set_delete_confirm_mode(RemminaConnectionWindow *cnnwin, RemminaConnectionWindowOnDeleteConfirmMode mode)
{
	TRACE_CALL(__func__);
	cnnwin->priv->on_delete_confirm_mode = mode;
}

/**
 * Deletes a RemminaMessagePanel from the current cnnobj
 * and if it was visible, make visible the last remaining one.
 */
void rco_destroy_message_panel(RemminaConnectionObject *cnnobj, RemminaMessagePanel *mp)
{
	TRACE_CALL(__func__);
	RemminaMessagePanel *lastPanel;
	gboolean was_visible;
	GtkWidget *page;
	GtkWidget* child;
	page = nb_find_page_by_cnnobj(cnnobj->cnnwin->priv->notebook, cnnobj);


	child = gtk_widget_get_first_child(page);
	while(child != NULL){
		if ((RemminaMessagePanel *)child == mp){
				break;
		}
		child = gtk_widget_get_next_sibling(child);
	}

	if (child == NULL) {
		printf("Remmina: Warning. There was a request to destroy a RemminaMessagePanel that is not on the page\n");
		return;
	}
	was_visible = gtk_widget_is_visible(GTK_WIDGET(mp));
	gtk_box_remove(GTK_BOX(page), GTK_WIDGET(mp));

	/* And now, show the last remaining message panel, if needed */
	if (was_visible) {


		lastPanel = NULL;
		child = gtk_widget_get_first_child(page);
		while(child != NULL){
			if  (G_TYPE_CHECK_INSTANCE_TYPE(child, REMMINA_TYPE_MESSAGE_PANEL)){
					lastPanel = (RemminaMessagePanel*)child;
			}
			child = gtk_widget_get_next_sibling(child);
		}

		if (lastPanel)
			gtk_widget_set_visible(GTK_WIDGET(lastPanel), TRUE);
		else if (cnnobj->connected && cnnobj->proto)
			remmina_protocol_widget_grab_focus(REMMINA_PROTOCOL_WIDGET(cnnobj->proto));
	}
}

/**
 * Each cnnobj->page can have more than one RemminaMessagePanel, but 0 or 1 are visible.
 *
 * This function adds a RemminaMessagePanel to cnnobj->page, move it to top,
 * and makes it the only visible one.
 */
void rco_show_message_panel(RemminaConnectionObject *cnnobj, RemminaMessagePanel *mp)
{
	TRACE_CALL(__func__);
	GtkWidget *page, *child;

	if (!cnnobj || !cnnobj->cnnwin || !cnnobj->cnnwin->priv || !mp) {
		return;
	}

	/* Hides all RemminaMessagePanels childs of cnnobj->page */
	page = nb_find_page_by_cnnobj(cnnobj->cnnwin->priv->notebook, cnnobj);
	if (!page) {
		return;
	}
	child = gtk_widget_get_first_child(page);
	while(child != NULL){
		if (G_TYPE_CHECK_INSTANCE_TYPE(child, REMMINA_TYPE_MESSAGE_PANEL)){
				gtk_widget_set_visible(child, FALSE);
		}
		child = gtk_widget_get_next_sibling(child);
	}

	if (remmina_pref.mp_left){
		gtk_widget_set_halign(GTK_WIDGET(mp), GTK_ALIGN_START);
	}

	/* Add the new message panel at the top of cnnobj->page */
	gtk_box_append(GTK_BOX(page), GTK_WIDGET(mp));
	gtk_box_reorder_child_after(GTK_BOX(page), GTK_WIDGET(mp), NULL);

	/* Show the message panel */
	gtk_widget_set_visible(GTK_WIDGET(mp), TRUE);

	if (!gtk_widget_get_visible(GTK_WIDGET(cnnobj->cnnwin))) {
		gtk_window_present(GTK_WINDOW(cnnobj->cnnwin));
	}

	/* Focus the correct field of the RemminaMessagePanel */
	remmina_message_panel_focus_auth_entry(mp);
	gtk_widget_set_halign(GTK_WIDGET(mp), GTK_ALIGN_FILL);
}

static void rcw_fullscreen_on_monitor_num(GtkWindow *window, gint monitor_num)
{
	GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(window));
	if (display == NULL) {
		display = gdk_display_get_default();
	}
	if (display == NULL) {
		gtk_window_fullscreen(window);
		return;
	}
	GListModel *monitors = gdk_display_get_monitors(display);
	if (monitor_num >= 0 && monitor_num < g_list_model_get_n_items(monitors)) {
		GdkMonitor *mon = GDK_MONITOR(g_list_model_get_item(monitors, monitor_num));
		if (mon != NULL) {
			gtk_window_fullscreen_on_monitor(window, mon);
			g_object_unref(mon);
			return;
		}
	}
	gtk_window_fullscreen(window);
}

static void rcw_map_event_fullscreen_monitor(GtkWidget *widget, gpointer data)
{
	TRACE_CALL(__func__);
	MultimonWindow *w = RCW_MULTIMON(widget);
	if (w->priv == NULL) {
		return;
	}
	rcw_fullscreen_on_monitor_num(GTK_WINDOW(widget), w->priv->monitor);
}

// Multimonitor extra windows management

// Focusing management
static void rcw_other_fs_enter(GtkEventControllerMotion *controller, double x, double y, gpointer user_data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = (RemminaConnectionObject *)user_data;
	GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(controller));
	if (event != NULL) {
#if DEBUG_KB_GRABBING
		REMMINA_DEBUG("DEBUG_KB_GRABBING");
		print_crossing_event(event);
#endif
		if (gdk_crossing_event_get_mode(event) == GDK_CROSSING_UNGRAB) {
			// Someone steal our grab, take note and do not attempt to regrab
			rcw_keyboard_grab_request(cnnobj, FALSE);
			return;
		}
	}
	rcw_keyboard_grab_request(cnnobj, TRUE);
}

static void rcw_other_fs_leave(GtkEventControllerMotion *controller, gpointer user_data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = (RemminaConnectionObject *)user_data;
#if DEBUG_KB_GRABBING
	GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(controller));
	if (event != NULL) {
		REMMINA_DEBUG("DEBUG_KB_GRABBING");
		print_crossing_event(event);
	}
#endif
	rcw_keyboard_grab_request(cnnobj, FALSE);
}

static void rcw_other_fs_focus_in(GtkEventControllerFocus *controller, gpointer user_data)
{
	TRACE_CALL(__func__);
	RemminaConnectionObject *cnnobj = (RemminaConnectionObject *)user_data;
	GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(controller));
	MultimonWindow *w = RCW_MULTIMON(widget);

#if DEBUG_KB_GRABBING
	REMMINA_DEBUG("DEBUG_KB_GRABBING: rcw_other_fs_focus_in");
#endif
	if (IS_WAYLAND(w)) {
		rcw_restore_widget_areas(cnnobj->cnnwin);
	}
	rcw_keyboard_grab_request(cnnobj, TRUE);
}

// RCW_MULTIMON object
static void remmina_fullscreen_window_dispose(GObject *object)
{
	MultimonWindow *fswin = RCW_MULTIMON(object);

	if (fswin->priv != NULL && fswin->priv->drawing_area != NULL) {
		gtk_window_set_child(GTK_WINDOW(fswin), NULL);
		fswin->priv->drawing_area = NULL;
	}
	g_signal_handlers_disconnect_by_func(G_OBJECT(fswin), G_CALLBACK(rcw_map_event_fullscreen_monitor), NULL);

	G_OBJECT_CLASS(multimon_window_parent_class)->dispose(object);
}

static void remmina_fullscreen_window_finalize(GObject *object)
{
	MultimonWindow *fswin = RCW_MULTIMON(object);

	if (fswin->priv != NULL) {
		g_free(fswin->priv);
		fswin->priv = NULL;
	}
	G_OBJECT_CLASS(multimon_window_parent_class)->finalize(object);
}

static void multimon_window_class_init(MultimonWindowClass *klass)
{
	TRACE_CALL(__func__);
	G_OBJECT_CLASS(klass)->dispose = remmina_fullscreen_window_dispose;
	G_OBJECT_CLASS(klass)->finalize = remmina_fullscreen_window_finalize;
}

static void multimon_window_init(MultimonWindow *fswin)
{
	TRACE_CALL(__func__);
	fswin->priv = g_new0(MultimonWindowPriv, 1);
	fswin->priv->drawing_area = NULL;

	g_signal_connect(G_OBJECT(fswin), "realize", G_CALLBACK(rcw_map_event_fullscreen_monitor), NULL);
}

static void rcw_normalize_monitors(RemminaConnectionWindowPriv*priv, int multimon_main_monitor) {
	// calculation to support translate monitors to 0,0. TODO: same thing for gaps between monitors?
	gboolean hasPrimary = FALSE;
	gint min_x = INT_MAX, min_y = INT_MAX;
	gint mostleft_monitor_y = 0, mosttop_monitor_x = 0;
	gint origin_shift_x = 0;
	gint origin_shift_y = 0;
	for (gint i = 0; i < priv->multimon_areas->len; ++i) {
		MultimonWindow* monwin = RCW_MULTIMON(g_ptr_array_index(priv->multimon_areas, i));		
		if (monwin->priv->isPrimary)
			hasPrimary = TRUE;
		if (monwin->priv->geometry.x < min_x) {
			min_x = monwin->priv->geometry.x;
			mostleft_monitor_y = monwin->priv->geometry.y;
		}
		if (monwin->priv->geometry.y < min_y) {
			min_y = monwin->priv->geometry.y;
			mosttop_monitor_x = monwin->priv->geometry.x;
		}
	}

	if (abs(mostleft_monitor_y - min_x) < abs(mosttop_monitor_x - min_y)) {
		origin_shift_x = min_x;
		origin_shift_y = mostleft_monitor_y;
	} else {
		origin_shift_x = mosttop_monitor_x;
		origin_shift_y = min_y;
	}
	for (gint i = 0; i < priv->multimon_areas->len; ++i) {
		MultimonWindow* monwin = RCW_MULTIMON(g_ptr_array_index(priv->multimon_areas, i));		
		if (!hasPrimary && multimon_main_monitor == i) {
			monwin->priv->isPrimary = TRUE;
		}
		monwin->priv->geometry.x -= origin_shift_x;
		monwin->priv->geometry.y -= origin_shift_y;
	}
	priv->multi_mon = priv->multimon_areas->len > 1;
}

static gint rcw_probe_monitors(RemminaConnectionObject *cnnobj, const gchar *monitorids_str)
{
	GdkDisplay *display = gdk_display_get_default();
	RemminaConnectionWindowPriv *priv = cnnobj->cnnwin->priv;
	gint multimon_main_monitor = -1;
	GListModel *monitors = gdk_display_get_monitors(display);
	gint n_monitors = g_list_model_get_n_items(monitors);
	gint first_monitor = -1;
	gint first_filtered_monitor = INT_MAX;
	gchar **monitorids = NULL;

	if (monitorids_str != NULL) {
		monitorids = g_strsplit(monitorids_str, ",", -1);
	}

	const GdkRectangle primary_monitor_geometry = rcw_first_monitor_geometry();

	priv->multi_mon = 0;
	if (priv->multimon_areas != NULL){
		g_ptr_array_free(priv->multimon_areas, TRUE);
	}

	priv->multimon_areas = g_ptr_array_new();
	REMMINA_DEBUG("number of monitors: %d", n_monitors);
	for (gint i = 0; i < n_monitors; ++i) {
		GdkMonitor *monitor = GDK_MONITOR(g_list_model_get_item(monitors, i));
		if (monitor == NULL) {
			g_warning("monitor %d is not accessible", i);
			continue;
		}

		const gchar *model = gdk_monitor_get_model(monitor);
		const gchar *manufacturer = gdk_monitor_get_manufacturer(monitor);

		REMMINA_DEBUG("monitor#%d: model=%s manufacturer=%s", i, model, manufacturer);

		if (monitorids != NULL) {
			gboolean found = FALSE;
			for (gint j = 0; monitorids[j] != NULL; j++) {
				gint64 number;
				gboolean is_number;
				is_number = g_ascii_string_to_signed(monitorids[j], 10, G_MININT, G_MAXINT, &number, NULL);
				if ((is_number && number == i) ||
				    g_strcmp0(monitorids[j], manufacturer) == 0 ||
				    g_strcmp0(monitorids[j], model) == 0) {
					found = TRUE;
					if (j < first_filtered_monitor) {
						first_filtered_monitor = j;
						first_monitor = i;
					}
					break;
				}
			}
			if (!found) {
				REMMINA_DEBUG("monitor %d ignored (from configuration)", i);
				g_object_unref(monitor);
				continue;
			}
		}

		if (first_monitor == -1) {
			first_monitor = i;
		}
		MultimonWindow *fullscreenWindow = RCW_MULTIMON(g_object_new(REMMINA_TYPE_MULTIMON_WINDOW, NULL));
		MultimonWindowPriv *wpriv = fullscreenWindow->priv;

		GtkEventControllerFocus *focus_ctrl = GTK_EVENT_CONTROLLER_FOCUS(gtk_event_controller_focus_new());
		gtk_widget_add_controller(GTK_WIDGET(fullscreenWindow), GTK_EVENT_CONTROLLER(focus_ctrl));
		g_signal_connect(focus_ctrl, "enter", G_CALLBACK(rcw_other_fs_focus_in), cnnobj);

		GtkEventControllerMotion *motion_ctrl = GTK_EVENT_CONTROLLER_MOTION(gtk_event_controller_motion_new());
		gtk_widget_add_controller(GTK_WIDGET(fullscreenWindow), GTK_EVENT_CONTROLLER(motion_ctrl));
		g_signal_connect(motion_ctrl, "enter", G_CALLBACK(rcw_other_fs_enter), cnnobj);
		g_signal_connect(motion_ctrl, "leave", G_CALLBACK(rcw_other_fs_leave), cnnobj);

		wpriv->scale = gdk_monitor_get_scale_factor(monitor);
		gdk_monitor_get_geometry(monitor, &wpriv->geometry);
		wpriv->physicalHeight = gdk_monitor_get_height_mm(monitor);
		wpriv->physicalWidth = gdk_monitor_get_width_mm(monitor);
		wpriv->isPrimary = FALSE; //TODO gtk4 gdk_monitor_is_primary(monitor);

		if (monitorids == NULL && gdk_rectangle_equal(&primary_monitor_geometry, &wpriv->geometry)) {
			wpriv->isPrimary = 1;
		}

		wpriv->monitor = i;
		// main monitor is either the primary, or first configured monitor
		if (wpriv->isPrimary && multimon_main_monitor == -1 && monitorids == NULL) {
			multimon_main_monitor = i;
		}
		g_ptr_array_add(priv->multimon_areas, fullscreenWindow);
		g_object_unref(monitor);
	}

	if (monitorids != NULL) {
		g_strfreev(monitorids);
	}

	if (multimon_main_monitor == -1) {
		multimon_main_monitor = first_monitor;
	}

	rcw_normalize_monitors(priv, multimon_main_monitor);

	return multimon_main_monitor;
}

static void rcw_create_widget_areas(RemminaConnectionObject *cnnobj)
{
	TRACE_CALL(__func__);
	g_return_if_fail(cnnobj != NULL && cnnobj->cnnwin != NULL && cnnobj->cnnwin->priv != NULL);

	RemminaConnectionWindow *cnnwin = cnnobj->cnnwin;
	RemminaConnectionWindowPriv *priv = cnnwin->priv;
	gint multimon_main_monitor = -1;
	const gchar *monitorids_str = remmina_file_get_string(cnnobj->remmina_file, "monitorids");

	if (priv->multimon_areas != NULL) {
		rcw_dispose_widget_areas(priv);
	}

	multimon_main_monitor = rcw_probe_monitors(cnnobj, monitorids_str);
	if (multimon_main_monitor == -1 && monitorids_str != NULL && strlen(monitorids_str) > 0) {
		REMMINA_DEBUG("Multimonitor filtered all monitors, now using all available monitors");
		multimon_main_monitor = rcw_probe_monitors(cnnobj, NULL);
	}

	if (multimon_main_monitor == -1) {
		REMMINA_DEBUG("No monitors were found!");
		return;
	}

	REMMINA_DEBUG("total number of active monitors %d", priv->multimon_areas->len);
	const gchar *title = remmina_file_get_string(cnnobj->remmina_file, "name");
	for (gint i = 0; i < priv->multimon_areas->len; ++i) {
		MultimonWindow *fullscreenWindow = RCW_MULTIMON(g_ptr_array_index(priv->multimon_areas, i));
		MultimonWindowPriv *wpriv = fullscreenWindow->priv;
		if (wpriv->monitor != multimon_main_monitor) {	// main monitor is handled by the legacy code
			gtk_widget_set_name(GTK_WIDGET(fullscreenWindow), "remmina-connection-window-fullscreen");
			if (title != NULL) {
				gchar *childTitle = g_malloc(strlen(title) + 20);
				sprintf(childTitle, "%s#%d", title, wpriv->monitor);
				gtk_window_set_title(GTK_WINDOW(fullscreenWindow), childTitle);
				g_free(childTitle);
			}
		}
		REMMINA_DEBUG("monitor#%d (%s) primary=%d position=%dx%d size=%dx%d scale=%d",
			wpriv->monitor, wpriv->monitor == multimon_main_monitor ? "main" : "extra",
			wpriv->isPrimary, wpriv->geometry.x, wpriv->geometry.y, wpriv->geometry.width, wpriv->geometry.height, wpriv->scale);
	}
	priv->multimon_main_monitor = multimon_main_monitor;
}

static void *widget_area_last_restored_cnnwin = NULL;

static void rcw_iconify_widget_areas(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	g_return_if_fail(cnnwin != NULL && cnnwin->priv != NULL);
	if (cnnwin->priv->multimon_areas == NULL) {
		return;
	}

	widget_area_last_restored_cnnwin = NULL;
	for (guint i = 0; i < cnnwin->priv->multimon_areas->len; i++) {
		MultimonWindow *fswin = g_ptr_array_index(cnnwin->priv->multimon_areas, i);
		if (fswin != NULL && G_IS_OBJECT(fswin) && fswin->priv != NULL && fswin->priv->monitor != cnnwin->priv->multimon_main_monitor) {
			if (!fswin->priv->iconified) {
				gtk_window_minimize(GTK_WINDOW(fswin));
				if (IS_WAYLAND(fswin)) {
					gtk_widget_set_visible(GTK_WIDGET(fswin), FALSE);
				}
				fswin->priv->iconified = TRUE;
			}
		}
	}
}

// Windowing actions in multi monitor when a multimonitor connection gained the focus:
// 	in X11: unraise all other connection fullscreen windows
//  in Wayland: hide all other connection fullscreen windows that are not in common
static gboolean rcw_active_connection_changed(GtkWidget *widget, gpointer data)
{
	TRACE_CALL(__func__);
	if (REMMINA_IS_CONNECTION_WINDOW(widget) && REMMINA_IS_CONNECTION_WINDOW(data)) {
		RemminaConnectionWindow *receiver = RCW(widget);
		RemminaConnectionWindow *sender = RCW(data);
		if (sender != receiver && receiver->priv != NULL && receiver->priv->multimon_areas != NULL) {
			if (IS_WAYLAND(widget)) {
				GHashTable *sender_monitors = g_hash_table_new(g_direct_hash, g_direct_equal);
				if (sender->priv->multimon_areas != NULL) {
					for (guint i = 0; i < sender->priv->multimon_areas->len; i++) {
						MultimonWindow *fswin = g_ptr_array_index(sender->priv->multimon_areas, i);
						g_hash_table_insert(sender_monitors, GINT_TO_POINTER(fswin->priv->monitor), NULL);
					}
				}
				g_hash_table_insert(sender_monitors, GINT_TO_POINTER(sender->priv->multimon_main_monitor), NULL);
				for (guint i = 0; i < receiver->priv->multimon_areas->len; i++) {
					MultimonWindow *fswin = g_ptr_array_index(receiver->priv->multimon_areas, i);
					if (fswin != NULL && g_hash_table_contains(sender_monitors, GINT_TO_POINTER(fswin->priv->monitor))) {
						if (!fswin->priv->iconified) {
							gtk_widget_set_visible(GTK_WIDGET(fswin), FALSE);
							fswin->priv->iconified = TRUE;
						}
					}
				}
				g_hash_table_destroy(sender_monitors);
			}
		}
		return TRUE;
	}
	return FALSE;
}

static void rcw_show_widget_areas(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	g_return_if_fail(cnnwin != NULL && cnnwin->priv != NULL);
	if (cnnwin->priv->multimon_areas == NULL) {
		return;
	}

	REMMINA_DEBUG("rcw_show_widget_areas");
	for (guint i = 0; i < cnnwin->priv->multimon_areas->len; i++) {
		MultimonWindow *fswin = g_ptr_array_index(cnnwin->priv->multimon_areas, i);
		if (fswin != NULL && G_IS_OBJECT(fswin) && fswin->priv != NULL && fswin->priv->monitor != cnnwin->priv->multimon_main_monitor) {
			if (fswin->priv->drawing_area == NULL) {
				RemminaConnectionObject *cnnobj = rcw_get_visible_cnnobj(cnnwin);
				if (cnnobj && cnnobj->proto) {
					multimon_get_monitor_drawing_area(REMMINA_PROTOCOL_WIDGET(cnnobj->proto), i);
				}
			}
			if (fswin->priv->drawing_area != NULL) {
				rcw_fullscreen_on_monitor_num(GTK_WINDOW(fswin), fswin->priv->monitor);
				gtk_window_present(GTK_WINDOW(fswin));
			}
		}
	}
}

static gboolean rcw_is_any_multimon_window_active(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	g_return_val_if_fail(cnnwin != NULL && cnnwin->priv != NULL, FALSE);
	if (cnnwin->priv->multimon_areas == NULL) {
		return FALSE;
	}

	for (guint i = 0; i < cnnwin->priv->multimon_areas->len; i++) {
		MultimonWindow *fswin = g_ptr_array_index(cnnwin->priv->multimon_areas, i);
		if (fswin != NULL && G_IS_OBJECT(fswin) && fswin->priv != NULL &&
		    fswin->priv->monitor != cnnwin->priv->multimon_main_monitor &&
		    gtk_window_is_active(GTK_WINDOW(fswin))) {
			return TRUE;
		}
	}
	return FALSE;
}

static void rcw_restore_widget_areas(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	g_return_if_fail(cnnwin != NULL && cnnwin->priv != NULL);
	if (cnnwin->priv->multimon_areas == NULL) {
		return;
	}
	if (widget_area_last_restored_cnnwin == cnnwin) {
		return;
	}
	widget_area_last_restored_cnnwin = cnnwin;

	REMMINA_DEBUG("rcw_restore_widget_areas");
	// Signal all windows that which connection is active
	remmina_widget_pool_foreach(rcw_active_connection_changed, cnnwin);

	for (guint i = 0; i < cnnwin->priv->multimon_areas->len; i++) {
		MultimonWindow *fswin = g_ptr_array_index(cnnwin->priv->multimon_areas, i);
		if (fswin != NULL && G_IS_OBJECT(fswin) && fswin->priv != NULL && fswin->priv->monitor != cnnwin->priv->multimon_main_monitor && fswin->priv->drawing_area != NULL) {
			if (fswin->priv->iconified) {
				REMMINA_DEBUG("deiconify");
				fswin->priv->iconified = FALSE;
				gtk_window_unminimize(GTK_WINDOW(fswin));
				if (IS_WAYLAND(fswin)) {
					gtk_widget_set_visible(GTK_WIDGET(fswin), TRUE);
				}
			}
		}
	}
	if (IS_WAYLAND(cnnwin)) {
		gtk_widget_set_visible(GTK_WIDGET(cnnwin), TRUE);
	}
}

static void rcw_dispose_widget_areas(RemminaConnectionWindowPriv *priv)
{
	g_return_if_fail(priv != NULL);
	if (priv->multimon_areas == NULL) {
		return;
	}

	for (guint i = 0; i < priv->multimon_areas->len; i++) {
		MultimonWindow *fswin = g_ptr_array_index(priv->multimon_areas, i);
		if (fswin != NULL && G_IS_OBJECT(fswin)) {
			if (GTK_IS_WINDOW(fswin)) {
				gtk_window_destroy(GTK_WINDOW(fswin));
			}
		}
	}
	g_ptr_array_free(priv->multimon_areas, TRUE);
	priv->multimon_areas = NULL;
}

gint rcw_get_monitor_count(RemminaConnectionWindow *cnnwin)
{
	TRACE_CALL(__func__);
	g_return_val_if_fail(cnnwin != NULL && cnnwin->priv != NULL, 0);

	if (cnnwin->priv->multimon_areas == NULL) {
		return 0;
	}

	return cnnwin->priv->multimon_areas->len;
}

gboolean rcw_get_monitor_info(RemminaConnectionWindow *cnnwin, gint index, gboolean *is_primary, gint *x, gint *y, gint *width, gint *height, gint *phys_width_mm, gint *phys_height_mm)
{
	TRACE_CALL(__func__);
	g_return_val_if_fail(cnnwin != NULL && cnnwin->priv != NULL, FALSE);

	if (cnnwin->priv->multimon_areas == NULL || index >= cnnwin->priv->multimon_areas->len) {
		return FALSE;
	}

	MultimonWindow *monwin = RCW_MULTIMON(g_ptr_array_index(cnnwin->priv->multimon_areas, index));
	g_return_val_if_fail(monwin != NULL && monwin->priv != NULL, FALSE);

	if (is_primary != NULL) {
		*is_primary = (monwin->priv->isPrimary == 1);
	}
	if (x != NULL) {
		*x = cnnwin->priv->multimon_areas->len != 1 ? monwin->priv->geometry.x : 0;
	}
	if (y != NULL) {
		*y = cnnwin->priv->multimon_areas->len != 1 ? monwin->priv->geometry.y : 0;
	}
	if (width != NULL) {
		*width = monwin->priv->geometry.width;
	}
	if (height != NULL) {
		*height = monwin->priv->geometry.height;
	}
	if (phys_width_mm != NULL) {
		*phys_width_mm = monwin->priv->physicalWidth;
	}
	if (phys_height_mm != NULL) {
		*phys_height_mm = monwin->priv->physicalHeight;
	}

	return TRUE;
}


gint multimon_get_monitor_count(RemminaProtocolWidget *proto)
{
	TRACE_CALL(__func__);
	g_return_val_if_fail(proto != NULL && proto->cnnobj != NULL && proto->cnnobj->cnnwin != NULL, 0);
	return rcw_get_monitor_count(proto->cnnobj->cnnwin);
}

gboolean multimon_get_monitor_info(RemminaProtocolWidget *proto, gint index, gboolean *is_primary, gint *x, gint *y, gint *width, gint *height, gint *phys_width_mm, gint *phys_height_mm)
{
	TRACE_CALL(__func__);
	g_return_val_if_fail(proto != NULL && proto->cnnobj != NULL && proto->cnnobj->cnnwin != NULL, FALSE);
	return rcw_get_monitor_info(proto->cnnobj->cnnwin, index, is_primary, x, y, width, height, phys_width_mm, phys_height_mm);
}

int multimon_get_main_monitor_index(RemminaProtocolWidget *proto)
{
	TRACE_CALL(__func__);
	g_return_val_if_fail(proto != NULL && proto->cnnobj != NULL && proto->cnnobj->cnnwin != NULL
					&& proto->cnnobj->cnnwin->priv != NULL, -1);
	if (proto->cnnobj->cnnwin->priv->multimon_areas == NULL) {
		return -1;
	}

	RemminaConnectionWindowPriv *priv = proto->cnnobj->cnnwin->priv;
	for (gint i = 0; i < priv->multimon_areas->len; i++) {
		MultimonWindow *win = RCW_MULTIMON(g_ptr_array_index(priv->multimon_areas, i));
		if (win->priv->monitor == priv->multimon_main_monitor) {
			return i;
		}
	}
	return -1;
}

void multimon_set_monitor_drawing_area(RemminaProtocolWidget *proto, gint index, GtkWidget *drawing_area)
{
	TRACE_CALL(__func__);
	g_return_if_fail(proto != NULL && proto->cnnobj != NULL && proto->cnnobj->cnnwin != NULL
					&& proto->cnnobj->cnnwin->priv != NULL);
	if (proto->cnnobj->cnnwin->priv->multimon_areas == NULL || index >= proto->cnnobj->cnnwin->priv->multimon_areas->len) {
		return;
	}
	RemminaConnectionWindowPriv *priv = proto->cnnobj->cnnwin->priv;

	MultimonWindow *monwin = RCW_MULTIMON(g_ptr_array_index(priv->multimon_areas, index));
	if (monwin->priv->monitor == priv->multimon_main_monitor) {
		return;
	}
	if (monwin->priv->drawing_area != NULL) {
		gtk_window_set_child(GTK_WINDOW(monwin), NULL);
		monwin->priv->drawing_area = NULL;
	}
	monwin->priv->drawing_area = drawing_area;
	if (drawing_area != NULL) {
		gtk_window_set_child(GTK_WINDOW(monwin), drawing_area);
	}
}

GtkWidget *multimon_get_monitor_drawing_area(RemminaProtocolWidget *proto, gint index)
{
	TRACE_CALL(__func__);
	g_return_val_if_fail(proto != NULL && proto->cnnobj != NULL && proto->cnnobj->cnnwin != NULL
				     && proto->cnnobj->cnnwin->priv != NULL, NULL);
	if (proto->cnnobj->cnnwin->priv->multimon_areas == NULL || index >= proto->cnnobj->cnnwin->priv->multimon_areas->len) {
		return NULL;
	}
	RemminaConnectionWindowPriv *priv = proto->cnnobj->cnnwin->priv;

	MultimonWindow *monwin = RCW_MULTIMON(g_ptr_array_index(priv->multimon_areas, index));
	if (monwin->priv->monitor == priv->multimon_main_monitor) {
		return NULL;
	}
	if (monwin->priv->drawing_area == NULL) {
		monwin->priv->drawing_area = gtk_drawing_area_new();
		gtk_window_set_child(GTK_WINDOW(monwin), monwin->priv->drawing_area);
		gtk_widget_realize(monwin->priv->drawing_area);
	}
	if (proto->cnnobj->connected && !gtk_widget_get_visible(GTK_WIDGET(monwin))) {
		rcw_fullscreen_on_monitor_num(GTK_WINDOW(monwin), monwin->priv->monitor);
		gtk_window_present(GTK_WINDOW(monwin));
	}
	return monwin->priv->drawing_area;
}
