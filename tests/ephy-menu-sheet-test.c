/* -*- Mode: C; tab-width: 2; indent-tabs-mode: nil; c-basic-offset: 2 -*- */
/*
 *  Copyright © 2026 The Atoll authors
 *
 *  This file is part of Epiphany.
 *
 *  Epiphany is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  Epiphany is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with Epiphany.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "config.h"

#include "ephy-menu-sheet.h"

#include <adwaita.h>

static int activated;

static void
activate_cb (GSimpleAction *action,
             GVariant      *parameter,
             gpointer       user_data)
{
  if (parameter)
    g_assert_cmpstr (g_variant_get_string (parameter, NULL), ==, "target");

  activated++;
}

static const GActionEntry entries[] = {
  { "plain", activate_cb },
  { "target", activate_cb, "s" },
  { "off", activate_cb },
  { "gone", activate_cb },
  { "checked", activate_cb, NULL, "true" },
};

static GtkWidget *
find_row (GtkWidget  *widget,
          const char *title)
{
  if (ADW_IS_PREFERENCES_ROW (widget) &&
      g_strcmp0 (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (widget)), title) == 0)
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *row = find_row (child, title);

    if (row)
      return row;
  }

  return NULL;
}

static EphyMenuSheet *
create_sheet (GtkLabel *zoom_label)
{
  EphyMenuSheet *sheet = g_object_ref_sink (ephy_menu_sheet_new ());
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  g_autoptr (GMenu) menu = g_menu_new ();
  g_autoptr (GMenu) section = g_menu_new ();
  g_autoptr (GMenu) submenu = g_menu_new ();
  g_autoptr (GMenuItem) gone = g_menu_item_new ("Gone", "win.gone");
  g_autoptr (GMenuItem) zoom = g_menu_item_new (NULL, NULL);

  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), NULL);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (group), "off")), FALSE);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (group), "gone")), FALSE);

  g_menu_item_set_attribute (zoom, "custom", "s", "zoom_level");
  g_menu_append_item (menu, zoom);
  g_menu_append (section, "_Plain", "win.plain");
  g_menu_append (section, "Target", "win.target::target");
  g_menu_append (section, "Off", "win.off");
  g_menu_append (section, "Unknown", "nowhere.unknown");
  g_menu_append (section, "Checked", "win.checked");
  g_menu_item_set_attribute (gone, "hidden-when", "s", "action-disabled");
  g_menu_append_item (section, gone);
  g_menu_append_section (menu, NULL, G_MENU_MODEL (section));
  g_menu_append (submenu, "Inside", "win.plain");
  g_menu_append_submenu (menu, "More", G_MENU_MODEL (submenu));

  ephy_menu_sheet_add_action_group (sheet, "win", G_ACTION_GROUP (group));
  ephy_menu_sheet_append_menu (sheet, G_MENU_MODEL (menu), zoom_label);

  return sheet;
}

static void
test_rows (void)
{
  g_autoptr (GtkWidget) zoom_label = g_object_ref_sink (gtk_label_new ("100%"));
  g_autoptr (EphyMenuSheet) sheet = create_sheet (GTK_LABEL (zoom_label));
  GtkWidget *widget = adw_dialog_get_child (ADW_DIALOG (sheet));

  g_assert_true (gtk_widget_get_sensitive (find_row (widget, "_Plain")));
  g_assert_false (gtk_widget_get_sensitive (find_row (widget, "Off")));
  g_assert_false (gtk_widget_get_sensitive (find_row (widget, "Unknown")));
  g_assert_null (find_row (widget, "Gone"));
  g_assert_nonnull (find_row (widget, "Zoom"));
  g_assert_nonnull (find_row (widget, "More"));

  /* On a page of its own */
  g_assert_null (find_row (widget, "Inside"));
}

static void
test_no_zoom (void)
{
  g_autoptr (EphyMenuSheet) sheet = create_sheet (NULL);

  g_assert_null (find_row (adw_dialog_get_child (ADW_DIALOG (sheet)), "Zoom"));
}

static void
closed_cb (gboolean *closed)
{
  *closed = TRUE;
}

static void
test_activate (void)
{
  const char *titles[] = { "_Plain", "Target" };
  GtkWidget *window = adw_window_new ();

  gtk_window_set_default_size (GTK_WINDOW (window), 360, 600);
  adw_window_set_content (ADW_WINDOW (window), gtk_label_new ("page"));
  gtk_window_present (GTK_WINDOW (window));

  activated = 0;

  for (guint i = 0; i < G_N_ELEMENTS (titles); i++) {
    g_autoptr (EphyMenuSheet) sheet = create_sheet (NULL);
    gboolean closed = FALSE;

    g_signal_connect_swapped (sheet, "closed", G_CALLBACK (closed_cb), &closed);
    adw_dialog_present (ADW_DIALOG (sheet), window);
    adw_action_row_activate (ADW_ACTION_ROW (find_row (adw_dialog_get_child (ADW_DIALOG (sheet)), titles[i])));
    g_assert_cmpint (activated, ==, i + 1);

    while (!closed)
      g_main_context_iteration (NULL, TRUE);
  }

  gtk_window_destroy (GTK_WINDOW (window));
}

int
main (int   argc,
      char *argv[])
{
  gtk_test_init (&argc, &argv);
  adw_init ();

  g_test_add_func ("/src/ephy-menu-sheet/rows", test_rows);
  g_test_add_func ("/src/ephy-menu-sheet/no-zoom", test_no_zoom);
  g_test_add_func ("/src/ephy-menu-sheet/activate", test_activate);

  return g_test_run ();
}
