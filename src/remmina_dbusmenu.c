/*
 * Remmina - The GTK Remote Desktop Client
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


// Desktop panels query com.canonical.dbusmenu for StatusNotifierItem menus.
// The GLib-only ayatana-appindicator exports menus via org.gtk.Menus / org.gtk.Actions,
// which panels ignore. This code exports GMenuModel as a com.canonical.dbusmenu tree.


#include "config.h"
#include <gio/gio.h>
#include <glib/gi18n.h>
#include <string.h>

#include "remmina_dbusmenu.h"
#include "remmina_log.h"


static const gchar dbusmenu_xml[] =
    "<node>"
    "  <interface name='com.canonical.dbusmenu'>"
    "    <method name='GetLayout'>"
    "      <arg type='i'  name='parentId'      direction='in'/>"
    "      <arg type='i'  name='recursionDepth' direction='in'/>"
    "      <arg type='as' name='propertyNames'  direction='in'/>"
    "      <arg type='u'  name='revision'       direction='out'/>"
    "      <arg type='(ia{sv}av)' name='layout' direction='out'/>"
    "    </method>"
    "    <method name='GetGroupProperties'>"
    "      <arg type='ai' name='ids'           direction='in'/>"
    "      <arg type='as' name='propertyNames' direction='in'/>"
    "      <arg type='a(ia{sv})' name='properties' direction='out'/>"
    "    </method>"
    "    <method name='GetProperty'>"
    "      <arg type='i' name='id'   direction='in'/>"
    "      <arg type='s' name='name' direction='in'/>"
    "      <arg type='v' name='value' direction='out'/>"
    "    </method>"
    "    <method name='Event'>"
    "      <arg type='i' name='id'        direction='in'/>"
    "      <arg type='s' name='eventId'   direction='in'/>"
    "      <arg type='v' name='data'      direction='in'/>"
    "      <arg type='u' name='timestamp' direction='in'/>"
    "    </method>"
    "    <method name='EventGroup'>"
    "      <arg type='a(isvu)' name='events' direction='in'/>"
    "      <arg type='ai'      name='idErrors' direction='out'/>"
    "    </method>"
    "    <method name='AboutToShow'>"
    "      <arg type='i' name='id'         direction='in'/>"
    "      <arg type='b' name='needUpdate' direction='out'/>"
    "    </method>"
    "    <method name='AboutToShowGroup'>"
    "      <arg type='ai' name='ids'          direction='in'/>"
    "      <arg type='ai' name='updatesNeeded' direction='out'/>"
    "      <arg type='ai' name='idErrors'      direction='out'/>"
    "    </method>"
    "    <signal name='ItemsPropertiesUpdated'>"
    "      <arg type='a(ia{sv})' name='updatedProps'/>"
    "      <arg type='a(ias)'    name='removedProps'/>"
    "    </signal>"
    "    <signal name='LayoutUpdated'>"
    "      <arg type='u' name='revision'/>"
    "      <arg type='i' name='parent'/>"
    "    </signal>"
    "    <signal name='ItemActivationRequested'>"
    "      <arg type='i' name='id'/>"
    "      <arg type='u' name='timestamp'/>"
    "    </signal>"
    "    <property name='Version'        type='u'  access='read'/>"
    "    <property name='TextDirection'  type='s'  access='read'/>"
    "    <property name='Status'         type='s'  access='read'/>"
    "    <property name='IconThemePath'  type='as' access='read'/>"
    "  </interface>"
    "</node>";


typedef struct {
    gint          id;
    gchar        *action;
    GVariant     *target;
} DbusmenuItem;

typedef struct {
    GDBusConnection *connection;
    guint            registration_id;
    gchar           *object_path;

    GMenuModel      *menu_model;
    GActionGroup    *action_group;

    guint32          revision;

    GArray          *items;
    gint             next_id;
} DbusmenuState;

static DbusmenuState *state = NULL;

static void dbusmenu_item_clear(DbusmenuItem *item)
{
    g_free(item->action);
    if (item->target){
        g_variant_unref(item->target);
    }
}

static void clear_items(DbusmenuState *s)
{
    if (s->items) {
        for (guint i = 0; i < s->items->len; i++){
            dbusmenu_item_clear(&g_array_index(s->items, DbusmenuItem, i));
        }
        g_array_set_size(s->items, 0);
    }
    s->next_id = 1; //0 is reserved for root
}

static gint alloc_id(DbusmenuState *s, const gchar *action, GVariant *target)
{
    DbusmenuItem item;
    item.id = s->next_id++;
    item.action = g_strdup(action);
    item.target = target ? g_variant_ref(target) : NULL;
    g_array_append_val(s->items, item);
    return item.id;
}

static DbusmenuItem * find_item_by_id(DbusmenuState *s, gint id)
{
    for (guint i = 0; i < s->items->len; i++) {
        DbusmenuItem *item = &g_array_index(s->items, DbusmenuItem, i);
        if (item->id == id){
            return item;
        }
    }
    return NULL;
}



//com.canonical.dbusmenu layout format:
//  (ia{sv}av)
//  i       = item ID
//  a{sv}   = properties dict
//  av      = array of children 

static GVariant * serialize_menu_item(DbusmenuState *s, GMenuModel *model, gint item_idx)
{
    GVariantBuilder props;
    GVariantBuilder children;
    GMenuModel *submenu;
    GMenuModel *section;

    g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_init(&children, G_VARIANT_TYPE("av"));

    gchar *label = NULL;
    gchar *action = NULL;
    GVariant *target = NULL;
    GVariant *icon_v = NULL;

    g_menu_model_get_item_attribute(model, item_idx, G_MENU_ATTRIBUTE_LABEL, "s", &label);
    g_menu_model_get_item_attribute(model, item_idx, G_MENU_ATTRIBUTE_ACTION, "s", &action);
    target = g_menu_model_get_item_attribute_value(model, item_idx, G_MENU_ATTRIBUTE_TARGET, NULL);
    icon_v = g_menu_model_get_item_attribute_value(model, item_idx, "icon", NULL);

    gint id = alloc_id(s, action, target);

    if (label){
        g_variant_builder_add(&props, "{sv}", "label", g_variant_new_string(label));
    }

    //Extract icon name from GThemedIcon serialized variant
    if (icon_v) {
        GIcon *gicon = g_icon_deserialize(icon_v);
        if (gicon && G_IS_THEMED_ICON(gicon)) {
            const gchar * const *names = g_themed_icon_get_names(G_THEMED_ICON(gicon));
            if (names && names[0])
                g_variant_builder_add(&props, "{sv}", "icon-name", g_variant_new_string(names[0]));
        }
        if (gicon)
            g_object_unref(gicon);
        g_variant_unref(icon_v);
    }

    if (action){
        g_variant_builder_add(&props, "{sv}", "enabled", g_variant_new_boolean(TRUE));
    }

    //Check for submenu
    submenu = g_menu_model_get_item_link(model, item_idx, G_MENU_LINK_SUBMENU);
    if (submenu) {
        g_variant_builder_add(&props, "{sv}", "children-display", g_variant_new_string("submenu"));

        gint n = g_menu_model_get_n_items(submenu);
        for (gint i = 0; i < n; i++) {
            GVariant *child = serialize_menu_item(s, submenu, i);
            g_variant_builder_add(&children, "v", child);
        }
        g_object_unref(submenu);
    }

    // Check for section (flattened with separators)
    section = g_menu_model_get_item_link(model, item_idx, G_MENU_LINK_SECTION);
    if (section) {
        g_variant_builder_add(&props, "{sv}", "type", g_variant_new_string("separator"));
        gint n = g_menu_model_get_n_items(section);
        for (gint i = 0; i < n; i++) {
            GVariant *child = serialize_menu_item(s, section, i);
            g_variant_builder_add(&children, "v", child);
        }
        g_object_unref(section);
    }

    g_free(label);
    g_free(action);
    if (target){
        g_variant_unref(target);
    }

    return g_variant_new("(ia{sv}av)", id, &props, &children);
}

static GVariant * serialize_root(DbusmenuState *s)
{
    GVariantBuilder props;
    GVariantBuilder children;

    g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_init(&children, G_VARIANT_TYPE("av"));

    g_variant_builder_add(&props, "{sv}", "children-display", g_variant_new_string("submenu"));

    if (s->menu_model) {
        gint n = g_menu_model_get_n_items(s->menu_model);
        for (gint i = 0; i < n; i++) {
            GMenuModel *section = g_menu_model_get_item_link(s->menu_model, i, G_MENU_LINK_SECTION);
            if (section) {
                //Insert separator before section (except first)
                if (i > 0) {
                    gint sep_id = alloc_id(s, NULL, NULL);
                    GVariantBuilder sep_props;
                    GVariantBuilder sep_children;
                    g_variant_builder_init(&sep_props, G_VARIANT_TYPE("a{sv}"));
                    g_variant_builder_init(&sep_children, G_VARIANT_TYPE("av"));
                    g_variant_builder_add(&sep_props, "{sv}", "type", g_variant_new_string("separator"));
                    GVariant *sep = g_variant_new("(ia{sv}av)", sep_id, &sep_props, &sep_children);
                    g_variant_builder_add(&children, "v", sep);
                }

                gint sn = g_menu_model_get_n_items(section);
                for (gint j = 0; j < sn; j++) {
                    GVariant *child = serialize_menu_item(s, section, j);
                    g_variant_builder_add(&children, "v", child);
                }
                g_object_unref(section);
            } else {
                GVariant *child = serialize_menu_item(s, s->menu_model, i);
                g_variant_builder_add(&children, "v", child);
            }
        }
    }

    return g_variant_new("(ia{sv}av)", 0, &props, &children);
}

static void handle_method_call(GDBusConnection       *connection,
                   const gchar           *sender,
                   const gchar           *object_path,
                   const gchar           *interface_name,
                   const gchar           *method_name,
                   GVariant              *parameters,
                   GDBusMethodInvocation *invocation,
                   gpointer               user_data)
{
    DbusmenuState *s = (DbusmenuState *)user_data;

    if (g_strcmp0(method_name, "GetLayout") == 0) {
        clear_items(s);
        GVariant *layout = serialize_root(s);
        g_dbus_method_invocation_return_value(invocation,
            g_variant_new("(u@(ia{sv}av))", s->revision, layout));

    } else if (g_strcmp0(method_name, "AboutToShow") == 0) {
        g_dbus_method_invocation_return_value(invocation,
            g_variant_new("(b)", FALSE));

    } else if (g_strcmp0(method_name, "AboutToShowGroup") == 0) {
        GVariantBuilder updates, errors;
        g_variant_builder_init(&updates, G_VARIANT_TYPE("ai"));
        g_variant_builder_init(&errors, G_VARIANT_TYPE("ai"));
        g_dbus_method_invocation_return_value(invocation,
            g_variant_new("(aiai)", &updates, &errors));

    } else if (g_strcmp0(method_name, "Event") == 0) {
        gint32 id;
        gchar *event_id = NULL;
        GVariant *data_v = NULL;
        guint32 timestamp;

        g_variant_get(parameters, "(isvu)", &id, &event_id, &data_v, &timestamp);

        if (g_strcmp0(event_id, "clicked") == 0 && s->action_group) {
            DbusmenuItem *item = find_item_by_id(s, id);
            if (item && item->action) {
                /* Strip "app." prefix if present */
                const gchar *action_name = item->action;
                if (g_str_has_prefix(action_name, "app."))
                    action_name += 4;

                if (g_action_group_has_action(s->action_group, action_name)) {
                    g_action_group_activate_action(s->action_group, action_name, item->target);
                }
            }
        }

        g_free(event_id);
        if (data_v) g_variant_unref(data_v);
        g_dbus_method_invocation_return_value(invocation, NULL);

    } else if (g_strcmp0(method_name, "EventGroup") == 0) {
        GVariantBuilder errors;
        g_variant_builder_init(&errors, G_VARIANT_TYPE("ai"));

        GVariantIter *iter = NULL;
        g_variant_get(parameters, "(a(isvu))", &iter);
        gint32 id;
        gchar *event_id = NULL;
        GVariant *data_v = NULL;
        guint32 timestamp;
        while (g_variant_iter_loop(iter, "(isvu)", &id, &event_id, &data_v, &timestamp)) {
            if (g_strcmp0(event_id, "clicked") == 0 && s->action_group) {
                DbusmenuItem *item = find_item_by_id(s, id);
                if (item && item->action) {
                    const gchar *action_name = item->action;
                    if (g_str_has_prefix(action_name, "app."))
                        action_name += 4;
                    if (g_action_group_has_action(s->action_group, action_name))
                        g_action_group_activate_action(s->action_group, action_name, item->target);
                }
            }
        }
        g_variant_iter_free(iter);

        g_dbus_method_invocation_return_value(invocation,
            g_variant_new("(ai)", &errors));

    } else if (g_strcmp0(method_name, "GetGroupProperties") == 0) {
        GVariantBuilder result;
        g_variant_builder_init(&result, G_VARIANT_TYPE("a(ia{sv})"));
        g_dbus_method_invocation_return_value(invocation,
            g_variant_new("(a(ia{sv}))", &result));

    } else if (g_strcmp0(method_name, "GetProperty") == 0) {
        gint32 id;
        gchar *prop_name = NULL;
        g_variant_get(parameters, "(is)", &id, &prop_name);

        if (g_strcmp0(prop_name, "children-display") == 0 && id == 0) {
            g_dbus_method_invocation_return_value(invocation,
                g_variant_new("(v)", g_variant_new_string("submenu")));
        } else {
            g_dbus_method_invocation_return_value(invocation,
                g_variant_new("(v)", g_variant_new_string("")));
        }
        g_free(prop_name);

    } else {
        g_dbus_method_invocation_return_error(invocation,
            G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD,
            "Unknown method: %s", method_name);
    }
}

static GVariant *
handle_get_property(GDBusConnection  *connection,
                    const gchar      *sender,
                    const gchar      *object_path,
                    const gchar      *interface_name,
                    const gchar      *property_name,
                    GError          **error,
                    gpointer          user_data)
{
    if (g_strcmp0(property_name, "Version") == 0)
        return g_variant_new_uint32(3);
    if (g_strcmp0(property_name, "TextDirection") == 0)
        return g_variant_new_string("ltr");
    if (g_strcmp0(property_name, "Status") == 0)
        return g_variant_new_string("normal");
    if (g_strcmp0(property_name, "IconThemePath") == 0) {
        GVariantBuilder b;
        g_variant_builder_init(&b, G_VARIANT_TYPE("as"));
        return g_variant_builder_end(&b);
    }

    g_set_error(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_PROPERTY,
                "Unknown property: %s", property_name);
    return NULL;
}

static const GDBusInterfaceVTable dbusmenu_vtable = {
    handle_method_call,
    handle_get_property,
    NULL  /* set_property */
};

void remmina_dbusmenu_export(GDBusConnection *connection,
                        const gchar     *path,
                        GMenuModel      *menu_model,
                        GActionGroup    *action_group)
{
    GError *error = NULL;
    GDBusNodeInfo *node_info;

    if (state) {
        // Already exported, just update
        remmina_dbusmenu_update(menu_model, action_group);
        return;
    }

    state = g_new0(DbusmenuState, 1);
    state->connection = g_object_ref(connection);
    state->object_path = g_strdup(path);
    state->menu_model = g_object_ref(menu_model);
    state->action_group = g_object_ref(action_group);
    state->revision = 1;
    state->items = g_array_new(FALSE, TRUE, sizeof(DbusmenuItem));
    state->next_id = 1;

    node_info = g_dbus_node_info_new_for_xml(dbusmenu_xml, &error);
    if (!node_info) {
        g_warning("remmina_dbusmenu: Failed to parse interface XML: %s", error->message);
        g_error_free(error);
        return;
    }

    state->registration_id = g_dbus_connection_register_object(
        connection,
        path,
        node_info->interfaces[0],
        &dbusmenu_vtable,
        state,
        NULL,
        &error);

    g_dbus_node_info_unref(node_info);

    if (state->registration_id == 0) {
        g_warning("remmina_dbusmenu: Failed to register D-Bus object: %s", error->message);
        g_error_free(error);
    }
}

void remmina_dbusmenu_update(GMenuModel   *menu_model,
                        GActionGroup *action_group)
{
    if (!state){
        return;
    }

    if (state->menu_model){
        g_object_unref(state->menu_model);
    }
    state->menu_model = g_object_ref(menu_model);

    if (state->action_group){
        g_object_unref(state->action_group);
    }
    state->action_group = g_object_ref(action_group);

    state->revision++;
    clear_items(state);


    GError *error = NULL;
    g_dbus_connection_emit_signal(
        state->connection,
        NULL,
        state->object_path,
        "com.canonical.dbusmenu",
        "LayoutUpdated",
        g_variant_new("(ui)", state->revision, 0),
        &error);

    if (error) {
        g_warning("remmina_dbusmenu: Failed to emit LayoutUpdated: %s", error->message);
        g_error_free(error);
    }
}

void remmina_dbusmenu_unexport(void)
{
    if (!state){
        return;
    }

    if (state->registration_id > 0)
        g_dbus_connection_unregister_object(state->connection, state->registration_id);

    clear_items(state);
    g_array_free(state->items, TRUE);

    if (state->menu_model){
        g_object_unref(state->menu_model);
    }
    if (state->action_group){
        g_object_unref(state->action_group);
    }
    if (state->connection){
        g_object_unref(state->connection);
    }

    g_free(state->object_path);
    g_free(state);
    state = NULL;
}
