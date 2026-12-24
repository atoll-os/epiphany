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

#include "ephy-embed-container.h"
#include "ephy-file-helpers.h"
#include "ephy-location-entry.h"
#include "ephy-opensearch-autodiscovery-link.h"
#include "ephy-shell.h"
#include "ephy-site-menu-button.h"
#include "ephy-window.h"

static GtkWidget *
find_widget (GtkWidget *widget,
             GType      type)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_widget (child, type);

    if (found)
      return found;
  }

  return NULL;
}

/* The menu that the search engines are in, and where the first one is */
static GMenuModel *
find_engines (GMenuModel *menu,
              int        *position)
{
  for (int i = 0; i < g_menu_model_get_n_items (menu); i++) {
    const char *links[] = { G_MENU_LINK_SECTION, G_MENU_LINK_SUBMENU };
    g_autofree char *action = NULL;

    if (g_menu_model_get_item_attribute (menu, i, G_MENU_ATTRIBUTE_ACTION, "s", &action) &&
        strcmp (action, "win.add-search-engine") == 0) {
      *position = i;
      return menu;
    }

    for (guint j = 0; j < G_N_ELEMENTS (links); j++) {
      g_autoptr (GMenuModel) link = g_menu_model_get_item_link (menu, i, links[j]);
      GMenuModel *found = link ? find_engines (link, position) : NULL;

      if (found)
        return found;
    }
  }

  return NULL;
}

static void
assert_item (GMenuModel *menu,
             int         position,
             const char *expected_label,
             const char *expected_name)
{
  g_autofree char *label = NULL;
  g_autoptr (GVariant) target = g_menu_model_get_item_attribute_value (menu, position, G_MENU_ATTRIBUTE_TARGET, NULL);
  g_autofree const char **strings = g_variant_get_strv (target, NULL);

  g_assert_true (g_menu_model_get_item_attribute (menu, position, G_MENU_ATTRIBUTE_LABEL, "s", &label));
  g_assert_cmpstr (label, ==, expected_label);
  g_assert_cmpstr (strings[0], ==, expected_name);
}

static void
add_engine (GListModel *engines,
            const char *name)
{
  g_autofree char *url = g_strdup_printf ("https://example.org/%u.xml", g_list_model_get_n_items (engines));
  g_autoptr (EphyOpensearchAutodiscoveryLink) link = ephy_opensearch_autodiscovery_link_new (name, url);

  g_list_store_append (G_LIST_STORE (engines), link);
}

/* What the pages offer, in the menu of a window */
static GMenuModel *
offer_engines (EphyWindow *window,
               const char *first,
               const char *second,
               int        *position)
{
  EphyEmbed *embed = ephy_shell_new_tab (ephy_shell_get_default (), window, NULL, EPHY_NEW_TAB_JUMP);
  GListModel *engines = ephy_web_view_get_opensearch_engines (ephy_embed_get_web_view (embed));
  GtkWidget *entry = find_widget (GTK_WIDGET (window), EPHY_TYPE_LOCATION_ENTRY);
  GtkWidget *button = ephy_location_entry_get_site_menu_button (EPHY_LOCATION_ENTRY (entry));
  GMenuModel *menu;

  add_engine (engines, first);
  if (second)
    add_engine (engines, second);

  menu = find_engines (ephy_site_menu_button_get_menu_model (EPHY_SITE_MENU_BUTTON (button)), position);
  g_assert_nonnull (menu);

  return menu;
}

/* A menu shows its labels as they are, so the names must not be escaped */
static void
test_one_engine (void)
{
  EphyWindow *window = ephy_window_new ();
  int position;
  GMenuModel *menu = offer_engines (window, "Tide & <b>Time</b>", NULL, &position);

  assert_item (menu, position, "Add “Tide & <b>Time</b>”", "Tide & <b>Time</b>");

  gtk_window_destroy (GTK_WINDOW (window));
}

static void
test_two_engines (void)
{
  EphyWindow *window = ephy_window_new ();
  int position;
  GMenuModel *menu = offer_engines (window, "Tide & Time", "Wind < Weather", &position);

  g_assert_cmpint (position, ==, 0);
  assert_item (menu, 0, "Tide & Time", "Tide & Time");
  assert_item (menu, 1, "Wind < Weather", "Wind < Weather");

  gtk_window_destroy (GTK_WINDOW (window));
}

static GtkWidget *
find_label (GtkWidget  *widget,
            const char *part)
{
  if (GTK_IS_LABEL (widget) && strstr (gtk_label_get_label (GTK_LABEL (widget)), part))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_label (child, part);

    if (found)
      return found;
  }

  return NULL;
}

/* The name comes back in the message when the engine cannot be loaded */
static void
test_failure (void)
{
  const char *engine[] = { "Tide & <b>Time</b>", "http://127.0.0.1:1/tide.xml", NULL };
  EphyWindow *window = ephy_window_new ();
  GActionGroup *actions = ephy_window_get_action_group (window, "win");
  gint64 end = g_get_monotonic_time () + 10 * G_USEC_PER_SEC;
  GtkWidget *label = NULL;

  ephy_shell_new_tab (ephy_shell_get_default (), window, NULL, EPHY_NEW_TAB_JUMP);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (actions), "add-search-engine")), TRUE);
  g_action_group_activate_action (actions, "add-search-engine", g_variant_new_strv (engine, -1));

  while (!(label = find_label (GTK_WIDGET (window), "Tide & <b>Time</b>")) && g_get_monotonic_time () < end) {
    if (!g_main_context_iteration (NULL, FALSE))
      g_usleep (1000);
  }
  g_assert_nonnull (label);
  g_assert_false (gtk_label_get_use_markup (GTK_LABEL (label)));

  gtk_window_destroy (GTK_WINDOW (window));
}

int
main (int   argc,
      char *argv[])
{
  int ret;

  gtk_test_init (&argc, &argv);

  /* Web warns without a keyring */
  g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);

  if (!ephy_file_helpers_init (NULL, EPHY_FILE_HELPERS_TESTING_MODE | EPHY_FILE_HELPERS_ENSURE_EXISTS, NULL))
    g_error ("Something wrong happened with ephy_file_helpers_init()");

  _ephy_shell_create_instance (EPHY_EMBED_SHELL_MODE_BROWSER);
  /* Tests run at the same time on one bus. The second would be a remote instance, without the actions that a window needs */
  g_application_set_flags (G_APPLICATION (ephy_embed_shell_get_default ()),
                           g_application_get_flags (G_APPLICATION (ephy_embed_shell_get_default ())) | G_APPLICATION_NON_UNIQUE);
  g_assert_true (g_application_register (G_APPLICATION (ephy_embed_shell_get_default ()), NULL, NULL));

  g_test_add_func ("/src/ephy-site-menu-button/one-engine", test_one_engine);
  g_test_add_func ("/src/ephy-site-menu-button/two-engines", test_two_engines);
  g_test_add_func ("/src/ephy-site-menu-button/failure", test_failure);

  ret = g_test_run ();

  ephy_file_helpers_shutdown ();

  return ret;
}
