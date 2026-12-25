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
#include "ephy-wait.h"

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
  { "shortcuts", activate_cb },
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

/* What a tap does */
static void
activate_row (GtkWidget *row)
{
  g_signal_emit_by_name (row, "activate");
}

static GtkWidget *
create_window (void)
{
  GtkWidget *window = adw_window_new ();

  gtk_window_set_default_size (GTK_WINDOW (window), 360, 600);
  adw_window_set_content (ADW_WINDOW (window), gtk_label_new ("page"));
  gtk_window_present (GTK_WINDOW (window));

  return window;
}

static PrielMenuSheet *
present_sheet (GtkWidget          *window,
               GSimpleActionGroup *group)
{
  PrielMenuSheet *sheet;
  g_autoptr (GMenu) menu = g_menu_new ();
  g_autoptr (GMenu) section = g_menu_new ();
  g_autoptr (GMenu) submenu = g_menu_new ();
  g_autoptr (GMenuItem) address = g_menu_item_new (NULL, NULL);
  g_autoptr (GMenuItem) zoom = g_menu_item_new (NULL, NULL);
  g_autoptr (GtkWidget) zoom_label = g_object_ref_sink (gtk_label_new ("130%"));

  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), NULL);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (group), "off")), FALSE);

  g_menu_item_set_attribute (address, "custom", "s", EPHY_MENU_SHEET_ADDRESS);
  g_menu_append_item (menu, address);
  g_menu_item_set_attribute (zoom, "custom", "s", EPHY_MENU_SHEET_ZOOM);
  g_menu_append_item (menu, zoom);
  g_menu_append (section, "_Plain", "tab.plain");
  g_menu_append (section, "Target", "tab.target::target");
  g_menu_append (section, "Off", "tab.off");
  g_menu_append (section, "Unknown", "nowhere.unknown");
  g_menu_append_section (menu, NULL, G_MENU_MODEL (section));
  g_menu_append (submenu, "Inside", "tab.plain");
  g_menu_append (submenu, "Off inside", "tab.off");
  g_menu_append_submenu (menu, "More", G_MENU_MODEL (submenu));

  sheet = ephy_menu_sheet_new (G_MENU_MODEL (menu));
  ephy_menu_sheet_set_zoom (sheet, GTK_LABEL (zoom_label));
  ephy_menu_sheet_set_address (sheet, "example.org/tide");
  priel_menu_sheet_add_action_group (sheet, "tab", G_ACTION_GROUP (group));
  adw_dialog_present (ADW_DIALOG (sheet), window);

  return sheet;
}

static gboolean
shows (PrielMenuSheet *sheet,
       const char     *title)
{
  GtkWidget *row = find_row (adw_dialog_get_child (ADW_DIALOG (sheet)), title);

  return row && gtk_widget_get_visible (row);
}

/* Where a row is in its list */
static int
get_top (PrielMenuSheet *sheet,
         const char     *title)
{
  GtkWidget *row = find_row (adw_dialog_get_child (ADW_DIALOG (sheet)), title);

  g_assert_nonnull (row);

  return gtk_list_box_row_get_index (GTK_LIST_BOX_ROW (row));
}

static GtkWidget *
find_label (GtkWidget  *widget,
            const char *text)
{
  if (GTK_IS_LABEL (widget) && g_strcmp0 (gtk_label_get_text (GTK_LABEL (widget)), text) == 0)
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *label = find_label (child, text);

    if (label)
      return label;
  }

  return NULL;
}

static void
closed_cb (gboolean *closed)
{
  *closed = TRUE;
}

static void
test_rows (void)
{
  GtkWidget *window = create_window ();
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  PrielMenuSheet *sheet = present_sheet (window, group);

  g_assert_true (shows (sheet, "_Plain"));
  g_assert_true (shows (sheet, "Target"));
  g_assert_false (shows (sheet, "Off"));
  g_assert_false (shows (sheet, "Unknown"));

  g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (group), "off")), TRUE);
  g_assert_true (shows (sheet, "Off"));

  gtk_window_destroy (GTK_WINDOW (window));
}

static void
test_submenu (void)
{
  GtkWidget *window = create_window ();
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  PrielMenuSheet *sheet = present_sheet (window, group);

  /* On a page of its own */
  g_assert_false (shows (sheet, "Inside"));
  g_assert_true (shows (sheet, "More"));

  activate_row (find_row (adw_dialog_get_child (ADW_DIALOG (sheet)), "More"));
  g_assert_true (shows (sheet, "Inside"));
  g_assert_false (shows (sheet, "Off inside"));

  gtk_window_destroy (GTK_WINDOW (window));
}

/* Nobody can press them on a phone */
static void
test_shortcuts (void)
{
  GtkWidget *window = create_window ();
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  g_autoptr (GMenu) menu = g_menu_new ();
  PrielMenuSheet *sheet;

  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), NULL);
  g_menu_append (menu, "Preferences", "app.plain");
  g_menu_append (menu, "Shortcuts", "app.shortcuts");
  g_menu_append (menu, "Help", "app.plain");

  sheet = ephy_menu_sheet_new (G_MENU_MODEL (menu));
  priel_menu_sheet_add_action_group (sheet, "app", G_ACTION_GROUP (group));
  adw_dialog_present (ADW_DIALOG (sheet), window);
  g_assert_true (shows (sheet, "Preferences"));
  g_assert_false (shows (sheet, "Shortcuts"));

  /* The others are still where the menu has them */
  g_menu_remove (menu, 2);
  ephy_wait_for (!find_row (adw_dialog_get_child (ADW_DIALOG (sheet)), "Help"));
  g_assert_true (shows (sheet, "Preferences"));

  gtk_window_destroy (GTK_WINDOW (window));
}

/* The menu of a page changes while the page loads */
static void
test_change (void)
{
  GtkWidget *window = create_window ();
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  g_autoptr (GMenu) menu = g_menu_new ();
  g_autoptr (GMenu) section = g_menu_new ();
  g_autoptr (GMenu) late = g_menu_new ();
  PrielMenuSheet *sheet;

  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), NULL);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (group), "off")), FALSE);
  g_menu_append (section, "First", "tab.plain");
  g_menu_append (section, "Old", "tab.plain");
  g_menu_append (section, "Last", "tab.plain");
  g_menu_append_section (menu, NULL, G_MENU_MODEL (section));

  sheet = ephy_menu_sheet_new (G_MENU_MODEL (menu));
  priel_menu_sheet_add_action_group (sheet, "tab", G_ACTION_GROUP (group));
  adw_dialog_present (ADW_DIALOG (sheet), window);
  g_assert_true (shows (sheet, "Old"));

  g_menu_remove (section, 1);
  g_menu_insert (section, 1, "Tide & <b>Time</b>", "tab.plain");
  g_menu_insert (section, 1, "Off", "tab.off");
  g_menu_append (late, "Late", "tab.plain");
  g_menu_append_section (menu, NULL, G_MENU_MODEL (late));

  /* The sheet may follow its menu a little later */
  ephy_wait_for (shows (sheet, "Late"));
  g_assert_false (shows (sheet, "Old"));
  g_assert_false (shows (sheet, "Off"));
  g_assert_true (shows (sheet, "First"));
  g_assert_cmpint (get_top (sheet, "First"), <, get_top (sheet, "Tide & <b>Time</b>"));
  g_assert_cmpint (get_top (sheet, "Tide & <b>Time</b>"), <, get_top (sheet, "Last"));
  g_assert_nonnull (find_label (adw_dialog_get_child (ADW_DIALOG (sheet)), "Tide & <b>Time</b>"));

  /* A menu that was added follows as well */
  g_menu_append (late, "Later", "tab.plain");
  ephy_wait_for (shows (sheet, "Later"));

  /* The menu is still used when the sheet is gone */
  gtk_window_destroy (GTK_WINDOW (window));
  g_menu_remove_all (section);
}

static void
test_custom (void)
{
  GtkWidget *window = create_window ();
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  PrielMenuSheet *sheet = present_sheet (window, group);
  GtkWidget *content = adw_dialog_get_child (ADW_DIALOG (sheet));

  g_assert_true (shows (sheet, "Zoom"));
  g_assert_nonnull (find_label (content, "130%"));
  g_assert_nonnull (find_label (content, "example.org/tide"));

  gtk_window_destroy (GTK_WINDOW (window));
}

static void
test_activate (void)
{
  const char *titles[] = { "_Plain", "Target" };
  GtkWidget *window = create_window ();

  activated = 0;

  for (guint i = 0; i < G_N_ELEMENTS (titles); i++) {
    g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
    PrielMenuSheet *sheet = present_sheet (window, group);
    gboolean closed = FALSE;

    g_signal_connect_swapped (sheet, "closed", G_CALLBACK (closed_cb), &closed);
    activate_row (find_row (adw_dialog_get_child (ADW_DIALOG (sheet)), titles[i]));

    while (!closed)
      g_main_context_iteration (NULL, TRUE);
    g_assert_cmpint (activated, ==, i + 1);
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
  g_test_add_func ("/src/ephy-menu-sheet/submenu", test_submenu);
  g_test_add_func ("/src/ephy-menu-sheet/shortcuts", test_shortcuts);
  g_test_add_func ("/src/ephy-menu-sheet/change", test_change);
  g_test_add_func ("/src/ephy-menu-sheet/custom", test_custom);
  g_test_add_func ("/src/ephy-menu-sheet/activate", test_activate);

  return g_test_run ();
}
