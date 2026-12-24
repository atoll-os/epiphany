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
#include "ephy-prefs.h"
#include "ephy-settings.h"
#include "ephy-shell.h"
#include "ephy-wait.h"
#include "ephy-window.h"

/* The first one below @widget with the CSS name or class */
static GtkWidget *
find_widget (GtkWidget  *widget,
             const char *css)
{
  if (g_strcmp0 (gtk_widget_get_css_name (widget), css) == 0 || gtk_widget_has_css_class (widget, css))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_widget (child, css);

    if (found)
      return found;
  }

  return NULL;
}

static void
detached_cb (AdwTabView *view,
             AdwTabPage *page,
             int         position,
             GtkWidget **card)
{
  /* The overview shows this part again when it no longer needs the tab */
  g_assert_cmpfloat (gtk_widget_get_opacity (*card), ==, 1);
  *card = NULL;
}

typedef struct {
  EphyWindow *window;
  AdwTabView *view;
  AdwTabOverview *overview;
  GtkWidget *card;
} Fixture;

/* Two tabs. The first is selected, so its thumbnail is the first as well. */
static void
set_up (Fixture       *fixture,
        gconstpointer  data)
{
  fixture->window = ephy_window_new ();
  ephy_shell_new_tab (ephy_shell_get_default (), fixture->window, NULL, EPHY_NEW_TAB_JUMP);
  gtk_window_set_default_size (GTK_WINDOW (fixture->window), 360, 720);
  gtk_window_present (GTK_WINDOW (fixture->window));

  fixture->overview = ADW_TAB_OVERVIEW (find_widget (GTK_WIDGET (fixture->window), "taboverview"));
  fixture->view = adw_tab_overview_get_view (fixture->overview);
  ephy_wait_for (gtk_widget_get_mapped (GTK_WIDGET (fixture->view)) &&
                 gtk_widget_get_width (GTK_WIDGET (fixture->view)) > 0);

  ephy_shell_new_tab (ephy_shell_get_default (), fixture->window, NULL, 0);
  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->view), ==, 2);
  g_assert_true (adw_tab_view_get_selected_page (fixture->view) == adw_tab_view_get_nth_page (fixture->view, 0));

  fixture->card = find_widget (find_widget (GTK_WIDGET (fixture->overview), "tabthumbnail"), "card");
  g_assert_nonnull (fixture->card);
  g_signal_connect (fixture->view, "page-detached", G_CALLBACK (detached_cb), &fixture->card);
}

static void
tear_down (Fixture       *fixture,
           gconstpointer  data)
{
  g_signal_handlers_disconnect_by_func (fixture->view, detached_cb, &fixture->card);
  g_settings_reset (EPHY_SETTINGS_MAIN, EPHY_PREFS_WARN_ON_CLOSE_UNSUBMITTED_DATA);
  gtk_window_destroy (GTK_WINDOW (fixture->window));
}

/* The button that closes a tab can be tapped as soon as the overview starts to open */
static void
test_button (Fixture       *fixture,
             gconstpointer  data)
{
  /* The tab is closed at once then */
  g_settings_set_boolean (EPHY_SETTINGS_MAIN, EPHY_PREFS_WARN_ON_CLOSE_UNSUBMITTED_DATA, FALSE);

  adw_tab_overview_set_open (fixture->overview, TRUE);
  g_assert_cmpfloat (gtk_widget_get_opacity (fixture->card), ==, 0);
  g_signal_emit_by_name (find_widget (fixture->card, "tab-close-button"), "clicked");

  ephy_wait_for (!fixture->card);
  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->view), ==, 1);
}

/* The page is asked for unsaved forms, and answers while the overview moves */
static void
test_late_answer (Fixture       *fixture,
                  gconstpointer  data)
{
  adw_tab_view_close_page (fixture->view, adw_tab_view_get_nth_page (fixture->view, 0));

  /* The answer takes a second at most. The overview is on its way for longer than that. */
  for (int i = 0; i < 16; i++) {
    gint64 end = g_get_monotonic_time () + 100 * 1000;

    adw_tab_overview_set_open (fixture->overview, !adw_tab_overview_get_open (fixture->overview));
    while (g_get_monotonic_time () < end) {
      if (!g_main_context_iteration (NULL, FALSE))
        g_usleep (1000);
    }
  }
  adw_tab_overview_set_open (fixture->overview, TRUE);

  ephy_wait_for (!fixture->card);
  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->view), ==, 1);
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

  g_test_add ("/src/ephy-window/tab-overview/button", Fixture, NULL, set_up, test_button, tear_down);
  g_test_add ("/src/ephy-window/tab-overview/late-answer", Fixture, NULL, set_up, test_late_answer, tear_down);

  ret = g_test_run ();

  ephy_file_helpers_shutdown ();

  return ret;
}
