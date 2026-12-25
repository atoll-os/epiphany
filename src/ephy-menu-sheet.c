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

/* What Web adds to Priel's menu sheet, which stands in for a popover menu in
 * narrow windows. */

static GMenuModel *leave_out_disabled (GMenuModel *menu);

static void
items_changed_cb (GMenuModel *menu,
                  int         position,
                  int         removed,
                  int         added,
                  GMenu      *copy)
{
  for (int i = 0; i < removed; i++)
    g_menu_remove (copy, position);

  for (int i = position; i < position + added; i++) {
    const char *links[] = { G_MENU_LINK_SECTION, G_MENU_LINK_SUBMENU };
    g_autoptr (GMenuItem) item = g_menu_item_new_from_model (menu, i);
    g_autoptr (GVariant) action = g_menu_item_get_attribute_value (item, G_MENU_ATTRIBUTE_ACTION, NULL);

    if (action)
      g_menu_item_set_attribute (item, "hidden-when", "s", "action-disabled");

    /* There is no keyboard to press them on. The item stays, for the positions
     * of the others, with an action that does not exist, so it never shows. */
    if (action && g_variant_is_of_type (action, G_VARIANT_TYPE_STRING) &&
        g_str_equal (g_variant_get_string (action, NULL), "app.shortcuts"))
      g_menu_item_set_attribute (item, G_MENU_ATTRIBUTE_ACTION, "s", "none.shortcuts");

    for (guint j = 0; j < G_N_ELEMENTS (links); j++) {
      g_autoptr (GMenuModel) link = g_menu_item_get_link (item, links[j]);
      g_autoptr (GMenuModel) link_copy = link ? leave_out_disabled (link) : NULL;

      if (link_copy)
        g_menu_item_set_link (item, links[j], link_copy);
    }

    g_menu_insert_item (copy, i, item);
  }
}

/* A menu at the pointer keeps the place of what cannot be done now. In a sheet,
 * which has to be scrolled, that only makes the way to the rest longer. The
 * copy follows @menu, which can change while a page loads. */
static GMenuModel *
leave_out_disabled (GMenuModel *menu)
{
  GMenu *copy = g_menu_new ();

  items_changed_cb (menu, 0, 0, g_menu_model_get_n_items (menu), copy);
  g_signal_connect_object (menu, "items-changed", G_CALLBACK (items_changed_cb), copy, G_CONNECT_DEFAULT);
  g_object_set_data_full (G_OBJECT (copy), "ephy-menu", g_object_ref (menu), g_object_unref);

  return G_MENU_MODEL (copy);
}

/**
 * ephy_menu_sheet_new:
 * @menu: the menu to show
 *
 * Creates a sheet without the items of @menu that cannot be used, and without
 * the window with the keyboard shortcuts.
 */
PrielMenuSheet *
ephy_menu_sheet_new (GMenuModel *menu)
{
  g_autoptr (GMenuModel) usable = leave_out_disabled (menu);

  return PRIEL_MENU_SHEET (priel_menu_sheet_new (usable));
}

/**
 * ephy_menu_sheet_set_zoom:
 * @sheet: a sheet
 * @zoom_label: the label with the zoom level
 *
 * Fills the place that the menu has for the zoom.
 */
void
ephy_menu_sheet_set_zoom (PrielMenuSheet *sheet,
                          GtkLabel       *zoom_label)
{
  GtkWidget *row = g_object_new (ADW_TYPE_ACTION_ROW,
                                 "title", _("Zoom"),
                                 "activatable", FALSE,
                                 "focusable", FALSE,
                                 NULL);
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
  priel_menu_sheet_set_custom_child (sheet, EPHY_MENU_SHEET_ZOOM, row);
}

/**
 * ephy_menu_sheet_set_address:
 * @sheet: a sheet
 * @address: where a link leads to
 *
 * Fills the place that the menu has for the address.
 */
void
ephy_menu_sheet_set_address (PrielMenuSheet *sheet,
                             const char     *address)
{
  GtkWidget *label = gtk_label_new (address);

  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_wrap_mode (GTK_LABEL (label), PANGO_WRAP_WORD_CHAR);
  gtk_label_set_natural_wrap_mode (GTK_LABEL (label), GTK_NATURAL_WRAP_NONE);
  gtk_label_set_lines (GTK_LABEL (label), 3);
  /* The beginning says where the address leads to, so the end can go */
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_widget_set_margin_start (label, 12);
  gtk_widget_set_margin_end (label, 12);
  gtk_widget_set_margin_top (label, 12);
  gtk_widget_set_margin_bottom (label, 12);
  gtk_widget_add_css_class (label, "dimmed");

  priel_menu_sheet_set_custom_child (sheet, EPHY_MENU_SHEET_ADDRESS, label);
}
