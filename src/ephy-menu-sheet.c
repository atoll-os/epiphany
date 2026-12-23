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

#include <glib/gi18n.h>

/**
 * EphyMenuSheet:
 *
 * Shows menu models as a sheet with large rows. It stands in for a popover menu
 * in narrow windows, where the popover is too wide and its rows are too small
 * for a finger. Sections become groups, submenus become pages.
 */

struct _EphyMenuSheet {
  AdwDialog parent_instance;

  AdwNavigationView *navigation_view;
  GtkWidget *content;
  GHashTable *action_groups;
};

G_DEFINE_FINAL_TYPE (EphyMenuSheet, ephy_menu_sheet, ADW_TYPE_DIALOG)

static void add_items (EphyMenuSheet *self,
                       GtkWidget     *box,
                       GMenuModel    *menu,
                       GtkLabel      *zoom_label);

static GActionGroup *
lookup_action (EphyMenuSheet  *self,
               const char     *detailed_name,
               const char    **name)
{
  const char *dot = strchr (detailed_name, '.');
  g_autofree char *prefix = NULL;

  if (!dot)
    return NULL;

  prefix = g_strndup (detailed_name, dot - detailed_name);
  *name = dot + 1;

  return g_hash_table_lookup (self->action_groups, prefix);
}

static void
row_activated_cb (EphyMenuSheet *self,
                  AdwActionRow  *row)
{
  g_autofree char *detailed_name = g_strdup (g_object_get_data (G_OBJECT (row), "ephy-action"));
  GVariant *data = g_object_get_data (G_OBJECT (row), "ephy-target");
  g_autoptr (GVariant) target = data ? g_variant_ref (data) : NULL;
  const char *name = NULL;
  GActionGroup *group = lookup_action (self, detailed_name, &name);

  /* Closing the sheet can end it */
  if (group)
    g_object_ref (group);

  /* Close first: closing gives the focus back, and the action may move it. */
  adw_dialog_close (ADW_DIALOG (self));

  if (group) {
    g_action_group_activate_action (group, name, target);
    g_object_unref (group);
  }
}

static void
submenu_activated_cb (EphyMenuSheet *self,
                      AdwActionRow  *row)
{
  AdwNavigationPage *page = g_object_get_data (G_OBJECT (row), "ephy-page");

  adw_navigation_view_push (self->navigation_view, page);
}

static GtkWidget *
create_page_content (GtkWidget **box)
{
  GtkWidget *toolbar_view = adw_toolbar_view_new ();
  GtkWidget *scrolled_window = gtk_scrolled_window_new ();

  *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_start (*box, 12);
  gtk_widget_set_margin_end (*box, 12);
  gtk_widget_set_margin_top (*box, 6);
  gtk_widget_set_margin_bottom (*box, 18);

  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scrolled_window), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scrolled_window), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled_window), *box);

  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar_view), adw_header_bar_new ());
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar_view), scrolled_window);

  return toolbar_view;
}

static GtkWidget *
create_zoom_row (GtkLabel *zoom_label)
{
  GtkWidget *row = adw_action_row_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  const struct {
    const char *icon_name;
    const char *action_name;
    const char *tooltip;
  } buttons[] = {
    { "zoom-out-symbolic", "win.zoom-out", C_("tooltip", "Zoom Out") },
    { NULL, "win.zoom-normal", _("Restore Zoom") },
    { "zoom-in-symbolic", "win.zoom-in", C_("tooltip", "Zoom In") },
  };

  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), _("Zoom"));

  for (guint i = 0; i < G_N_ELEMENTS (buttons); i++) {
    GtkWidget *button = gtk_button_new ();

    if (buttons[i].icon_name)
      gtk_button_set_icon_name (GTK_BUTTON (button), buttons[i].icon_name);
    else
      g_object_bind_property (zoom_label, "label", button, "label", G_BINDING_SYNC_CREATE);

    gtk_widget_set_tooltip_text (button, buttons[i].tooltip);
    gtk_widget_set_valign (button, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request (button, 48, 48);
    gtk_widget_add_css_class (button, "flat");
    gtk_actionable_set_action_name (GTK_ACTIONABLE (button), buttons[i].action_name);
    gtk_box_append (GTK_BOX (box), button);
  }

  adw_action_row_add_suffix (ADW_ACTION_ROW (row), box);

  return row;
}

static GtkWidget *
create_submenu_row (EphyMenuSheet *self,
                    const char    *label,
                    GMenuModel    *submenu)
{
  GtkWidget *row = adw_action_row_new ();
  GtkWidget *box;
  GtkWidget *content = create_page_content (&box);
  g_auto (GStrv) parts = g_strsplit (label, "_", -1);
  g_autofree char *title = g_strjoinv ("", parts);

  add_items (self, box, submenu, NULL);

  adw_action_row_add_suffix (ADW_ACTION_ROW (row), gtk_image_new_from_icon_name ("go-next-symbolic"));
  g_object_set_data_full (G_OBJECT (row), "ephy-page",
                          g_object_ref_sink (adw_navigation_page_new (content, title)),
                          g_object_unref);
  g_signal_connect_object (row, "activated", G_CALLBACK (submenu_activated_cb), self, G_CONNECT_SWAPPED);

  return row;
}

static GtkWidget *
create_action_row (EphyMenuSheet *self,
                   GMenuModel    *menu,
                   int            index)
{
  g_autofree char *action = NULL;
  g_autoptr (GVariant) target = NULL;
  g_autoptr (GVariant) state = NULL;
  GActionGroup *group;
  GtkWidget *row;
  const char *name = NULL;
  gboolean enabled = FALSE;

  if (!g_menu_model_get_item_attribute (menu, index, G_MENU_ATTRIBUTE_ACTION, "s", &action))
    return NULL;

  target = g_menu_model_get_item_attribute_value (menu, index, G_MENU_ATTRIBUTE_TARGET, NULL);

  group = lookup_action (self, action, &name);
  if (group && !g_action_group_query_action (group, name, &enabled, NULL, NULL, NULL, &state))
    enabled = FALSE;

  /* What cannot be done now only makes the way to the rest longer */
  if (!enabled)
    return NULL;

  row = adw_action_row_new ();

  if (state && g_variant_is_of_type (state, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean (state)) {
    adw_action_row_add_suffix (ADW_ACTION_ROW (row), gtk_image_new_from_icon_name ("object-select-symbolic"));
    gtk_accessible_update_property (GTK_ACCESSIBLE (row),
                                    GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, _("On"),
                                    -1);
  }

  g_object_set_data_full (G_OBJECT (row), "ephy-action", g_steal_pointer (&action), g_free);
  if (target)
    g_object_set_data_full (G_OBJECT (row), "ephy-target", g_steal_pointer (&target), (GDestroyNotify)g_variant_unref);

  g_signal_connect_object (row, "activated", G_CALLBACK (row_activated_cb), self, G_CONNECT_SWAPPED);

  return row;
}

static void
add_items (EphyMenuSheet *self,
           GtkWidget     *box,
           GMenuModel    *menu,
           GtkLabel      *zoom_label)
{
  GtkWidget *group = NULL;
  int n_items = g_menu_model_get_n_items (menu);

  for (int i = 0; i < n_items; i++) {
    g_autoptr (GMenuModel) section = g_menu_model_get_item_link (menu, i, G_MENU_LINK_SECTION);
    g_autoptr (GMenuModel) submenu = g_menu_model_get_item_link (menu, i, G_MENU_LINK_SUBMENU);
    g_autofree char *label = NULL;
    g_autofree char *custom = NULL;
    GtkWidget *row;

    if (section) {
      add_items (self, box, section, zoom_label);
      group = NULL;
      continue;
    }

    g_menu_model_get_item_attribute (menu, i, G_MENU_ATTRIBUTE_LABEL, "s", &label);
    g_menu_model_get_item_attribute (menu, i, "custom", "s", &custom);

    if (g_strcmp0 (custom, "zoom_level") == 0)
      row = zoom_label ? create_zoom_row (zoom_label) : NULL;
    else if (submenu)
      row = create_submenu_row (self, label, submenu);
    else
      row = create_action_row (self, menu, i);

    if (!row)
      continue;

    if (label) {
      adw_preferences_row_set_use_markup (ADW_PREFERENCES_ROW (row), FALSE);
      adw_preferences_row_set_use_underline (ADW_PREFERENCES_ROW (row), TRUE);
      adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), label);
      gtk_list_box_row_set_activatable (GTK_LIST_BOX_ROW (row), TRUE);
    }

    if (!group) {
      group = adw_preferences_group_new ();
      gtk_box_append (GTK_BOX (box), group);
    }

    adw_preferences_group_add (ADW_PREFERENCES_GROUP (group), row);
  }
}

static void
ephy_menu_sheet_dispose (GObject *object)
{
  EphyMenuSheet *self = EPHY_MENU_SHEET (object);

  g_clear_pointer (&self->action_groups, g_hash_table_unref);

  G_OBJECT_CLASS (ephy_menu_sheet_parent_class)->dispose (object);
}

static void
ephy_menu_sheet_class_init (EphyMenuSheetClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = ephy_menu_sheet_dispose;
}

static void
ephy_menu_sheet_init (EphyMenuSheet *self)
{
  GtkWidget *content = create_page_content (&self->content);

  self->action_groups = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);

  self->navigation_view = ADW_NAVIGATION_VIEW (adw_navigation_view_new ());
  adw_navigation_view_add (self->navigation_view, adw_navigation_page_new (content, _("Menu")));

  gtk_widget_add_css_class (GTK_WIDGET (self), "menu-sheet");
  adw_dialog_set_title (ADW_DIALOG (self), _("Menu"));
  adw_dialog_set_content_width (ADW_DIALOG (self), 400);
  adw_dialog_set_child (ADW_DIALOG (self), GTK_WIDGET (self->navigation_view));
}

EphyMenuSheet *
ephy_menu_sheet_new (void)
{
  return g_object_new (EPHY_TYPE_MENU_SHEET, NULL);
}

/**
 * ephy_menu_sheet_add_action_group:
 * @self: an #EphyMenuSheet
 * @prefix: the prefix of the actions in the menus, for example "win"
 * @group: the actions
 *
 * Must be called before the menus that use the actions are added.
 */
void
ephy_menu_sheet_add_action_group (EphyMenuSheet *self,
                                  const char    *prefix,
                                  GActionGroup  *group)
{
  g_hash_table_insert (self->action_groups, g_strdup (prefix), g_object_ref (group));
}

/**
 * ephy_menu_sheet_set_subject:
 * @self: an #EphyMenuSheet
 * @title: what the menu is for, for example "Link"
 * @address: (nullable): where it leads to
 *
 * Shows what the menu is for above its items. Must be called before a menu is
 * added.
 */
void
ephy_menu_sheet_set_subject (EphyMenuSheet *self,
                             const char    *title,
                             const char    *address)
{
  GtkWidget *label;

  adw_dialog_set_title (ADW_DIALOG (self), title);
  adw_navigation_page_set_title (adw_navigation_view_get_visible_page (self->navigation_view), title);

  if (!address)
    return;

  label = gtk_label_new (address);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_wrap_mode (GTK_LABEL (label), PANGO_WRAP_WORD_CHAR);
  gtk_label_set_natural_wrap_mode (GTK_LABEL (label), GTK_NATURAL_WRAP_NONE);
  gtk_label_set_lines (GTK_LABEL (label), 3);
  /* The beginning says where the address leads to, so the end can go */
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_widget_add_css_class (label, "dimmed");
  gtk_box_append (GTK_BOX (self->content), label);
}

/**
 * ephy_menu_sheet_append_menu:
 * @self: an #EphyMenuSheet
 * @menu: the menu to show, as it is now
 * @zoom_label: (nullable): the label with the zoom level, if @menu has a place for it
 */
void
ephy_menu_sheet_append_menu (EphyMenuSheet *self,
                             GMenuModel    *menu,
                             GtkLabel      *zoom_label)
{
  add_items (self, self->content, menu, zoom_label);
}
