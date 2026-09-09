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

#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

// Export the com.canonical.dbusmenu interface on the given D-Bus path.
// Desktop panels query this interface for StatusNotifierItem menus.
void remmina_dbusmenu_export(GDBusConnection *connection,
                             const gchar *path,
                             GMenuModel *menu_model,
                             GActionGroup *action_group);

// Update the exported menu model and action group, and emit LayoutUpdated.
void remmina_dbusmenu_update(GMenuModel *menu_model,
                             GActionGroup *action_group);

// Unregister the com.canonical.dbusmenu D-Bus object and free resources.
void remmina_dbusmenu_unexport(void);

G_END_DECLS
