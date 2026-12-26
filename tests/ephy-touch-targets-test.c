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
#include "ephy-header-bar.h"
#include "ephy-prefs.h"
#include "ephy-settings.h"
#include "ephy-shell.h"
#include "ephy-wait.h"
#include "ephy-window.h"

#include <adwaita.h>

/* The bar with the button that closes the window. That of the page has none when it is narrow. */
static GtkWidget *
find_header_bar (GtkWidget *widget)
{
  if (GTK_IS_BUTTON (widget) && gtk_widget_has_css_class (widget, "close") && gtk_widget_get_mapped (widget))
    return gtk_widget_get_ancestor (widget, ADW_TYPE_HEADER_BAR);

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_header_bar (child);

    if (found)
      return found;
  }

  return NULL;
}

/* The smallest size of a button, for a finger: with its border */
static void
measure_buttons (GtkWidget *widget,
                 float     *size,
                 guint     *n_close)
{
  graphene_rect_t bounds;

  if (!gtk_widget_get_mapped (widget))
    return;

  if (GTK_IS_BUTTON (widget)) {
    g_assert_true (gtk_widget_compute_bounds (widget, widget, &bounds));
    g_test_message ("%s: %gx%g", gtk_widget_get_css_name (gtk_widget_get_parent (widget)), bounds.size.width, bounds.size.height);
    *size = MIN (*size, MIN (bounds.size.width, bounds.size.height));
    *n_close += gtk_widget_has_css_class (widget, "close");
    return;
  }

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    measure_buttons (child, size, n_close);
}

static int
largest_button (GtkWidget *widget)
{
  int height = 0;

  if (!gtk_widget_get_mapped (widget))
    return 0;

  if (GTK_IS_BUTTON (widget)) {
    graphene_rect_t bounds;

    g_assert_true (gtk_widget_compute_bounds (widget, widget, &bounds));
    return bounds.size.height;
  }

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    height = MAX (height, largest_button (child));

  return height;
}

static GtkWidget *
find_button (GtkWidget *widget)
{
  if (GTK_IS_BUTTON (widget) && gtk_widget_get_mapped (widget))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_button (child);

    if (found)
      return found;
  }

  return NULL;
}

static EphyWindow *
open_window (int width)
{
  EphyWindow *window = ephy_window_new ();

  ephy_shell_new_tab (ephy_shell_get_default (), window, NULL, EPHY_NEW_TAB_JUMP);
  gtk_window_set_default_size (GTK_WINDOW (window), width, 720);
  gtk_window_present (GTK_WINDOW (window));
  ephy_wait_for (gtk_widget_get_mapped (GTK_WIDGET (ephy_window_get_tab_view (window))) &&
                 gtk_widget_get_width (GTK_WIDGET (window)) > 0);

  return window;
}

/* The bar of the tab overview has the search, the menu and the button that closes the window */
static void
test_narrow (void)
{
  EphyWindow *window = open_window (360);
  GtkWidget *overview = gtk_widget_get_ancestor (GTK_WIDGET (ephy_window_get_tab_view (window)), ADW_TYPE_TAB_OVERVIEW);
  float size = G_MAXFLOAT;
  guint n_close = 0;

  adw_tab_overview_set_open (ADW_TAB_OVERVIEW (overview), TRUE);
  ephy_wait_for (find_header_bar (overview));
  measure_buttons (find_header_bar (overview), &size, &n_close);
  g_assert_cmpfloat (size, >=, 44);
  g_assert_cmpuint (n_close, ==, 1);
  gtk_window_destroy (GTK_WINDOW (window));
}

/* The same for the dialogs in the window */
static void
test_dialog (void)
{
  EphyWindow *window = open_window (360);
  AdwDialog *dialog = adw_dialog_new ();
  GtkWidget *view = adw_toolbar_view_new ();
  float size = G_MAXFLOAT;
  guint n_close = 0;

  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (view), adw_header_bar_new ());
  adw_dialog_set_child (dialog, view);
  adw_dialog_present (dialog, GTK_WIDGET (window));
  ephy_wait_for (find_header_bar (view));
  measure_buttons (view, &size, &n_close);
  g_assert_cmpfloat (size, >=, 44);
  g_assert_cmpuint (n_close, ==, 1);
  gtk_window_destroy (GTK_WINDOW (window));
}

/* Sizes change with a transition */
static void
settle (void)
{
  gint64 end = g_get_monotonic_time () + G_USEC_PER_SEC / 2;

  while (g_get_monotonic_time () < end) {
    if (!g_main_context_iteration (NULL, FALSE))
      g_usleep (1000);
  }
}

/* The address at the bottom is as high as before: it is large enough without Priel */
static void
test_address (void)
{
  EphyWindow *window = open_window (360);
  GtkWidget *address = GTK_WIDGET (ephy_header_bar_get_title_widget (EPHY_HEADER_BAR (ephy_window_get_header_bar (window))));
  GtkWidget *button;
  graphene_rect_t before, after;

  ephy_wait_for (gtk_widget_get_height (address) >= 44 && find_button (address));
  settle ();
  button = find_button (address);
  g_assert_true (gtk_widget_compute_bounds (button, address, &before));

  gtk_widget_remove_css_class (GTK_WIDGET (window), "priel-touch");
  settle ();
  g_assert_true (gtk_widget_compute_bounds (button, address, &after));
  g_test_message ("%gx%g, %gx%g", before.size.width, before.size.height, after.size.width, after.size.height);
  g_assert_true (graphene_rect_equal (&before, &after));
  gtk_window_destroy (GTK_WINDOW (window));
}

/* A wide window is GNOME's, also after it was narrow */
static void
test_wide (void)
{
  EphyWindow *window = open_window (900);
  GtkWidget *header_bar;

  ephy_wait_for (find_header_bar (GTK_WIDGET (window)));
  header_bar = find_header_bar (GTK_WIDGET (window));
  ephy_wait_for (largest_button (header_bar) > 0 && largest_button (header_bar) <= 34);
  g_assert_false (gtk_widget_has_css_class (GTK_WIDGET (window), "priel-touch"));

  gtk_window_set_default_size (GTK_WINDOW (window), 400, 720);
  ephy_wait_for (gtk_widget_has_css_class (GTK_WIDGET (window), "priel-touch"));
  gtk_window_set_default_size (GTK_WINDOW (window), 900, 720);
  ephy_wait_for (!gtk_widget_has_css_class (GTK_WIDGET (window), "priel-touch"));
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


  /* The question comes when the window of the test can be gone already */
  g_settings_set_boolean (EPHY_SETTINGS_MAIN, EPHY_PREFS_ASK_FOR_DEFAULT, FALSE);

  g_test_add_func ("/src/ephy-window/touch-targets/narrow", test_narrow);
  g_test_add_func ("/src/ephy-window/touch-targets/dialog", test_dialog);
  g_test_add_func ("/src/ephy-window/touch-targets/address", test_address);
  g_test_add_func ("/src/ephy-window/touch-targets/wide", test_wide);

  ret = g_test_run ();

  ephy_file_helpers_shutdown ();

  return ret;
}
