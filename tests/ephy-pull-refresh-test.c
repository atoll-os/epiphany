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

#include "ephy-file-helpers.h"
#include "ephy-pull-refresh.h"
#include "ephy-shell.h"

#include <priel.h>

typedef struct {
  GtkWidget *window;
  EphyPullRefresh *pull;
  PrielRefreshView *view;
  int reloads;
} Fixture;

static void
reload_cb (Fixture *fixture)
{
  fixture->reloads++;
}

static void
set_up (Fixture       *fixture,
        gconstpointer  data)
{
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  g_autoptr (GSimpleAction) action = g_simple_action_new ("reload", NULL);
  GtkWidget *web_view = ephy_web_view_new ();

  fixture->pull = EPHY_PULL_REFRESH (ephy_pull_refresh_new (EPHY_WEB_VIEW (web_view), web_view));
  fixture->view = PRIEL_REFRESH_VIEW (adw_bin_get_child (ADW_BIN (fixture->pull)));
  ephy_pull_refresh_set_active (fixture->pull, TRUE);

  g_signal_connect_swapped (action, "activate", G_CALLBACK (reload_cb), fixture);
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (action));

  fixture->window = gtk_window_new ();
  gtk_widget_insert_action_group (fixture->window, "toolbar", G_ACTION_GROUP (group));
  gtk_window_set_default_size (GTK_WINDOW (fixture->window), 360, 600);
  gtk_window_set_child (GTK_WINDOW (fixture->window), GTK_WIDGET (fixture->pull));
}

static void
tear_down (Fixture       *fixture,
           gconstpointer  data)
{
  gtk_window_destroy (GTK_WINDOW (fixture->window));
}

static void
release (Fixture *fixture)
{
  priel_refresh_view_set_refreshing (fixture->view, TRUE);
  g_signal_emit_by_name (fixture->view, "refresh-requested");
}

static void
load_changed_cb (WebKitWebView   *web_view,
                 WebKitLoadEvent  load_event,
                 GMainLoop       *loop)
{
  if (load_event == WEBKIT_LOAD_COMMITTED)
    g_main_loop_quit (loop);
}

static void
test_reload (Fixture       *fixture,
             gconstpointer  data)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  WebKitWebView *web_view = WEBKIT_WEB_VIEW (ephy_pull_refresh_get_web_view (fixture->pull));

  ephy_pull_refresh_handle_report (fixture->pull, "top");
  g_assert_true (ephy_pull_refresh_begin_touch (fixture->pull, TRUE));
  g_assert_true (priel_refresh_view_get_enabled (fixture->view));

  ephy_pull_refresh_handle_report (fixture->pull, "yes");
  release (fixture);
  g_assert_cmpint (fixture->reloads, ==, 1);
  g_assert_true (priel_refresh_view_get_refreshing (fixture->view));

  g_signal_connect (web_view, "load-changed", G_CALLBACK (load_changed_cb), loop);
  webkit_web_view_load_html (web_view, "<p>x", "http://localhost/");
  g_main_loop_run (loop);
  g_assert_false (priel_refresh_view_get_refreshing (fixture->view));
  g_assert_false (ephy_pull_refresh_begin_touch (fixture->pull, TRUE));
}

static void
test_no_answer (Fixture       *fixture,
                gconstpointer  data)
{
  ephy_pull_refresh_handle_report (fixture->pull, "top");
  ephy_pull_refresh_begin_touch (fixture->pull, TRUE);
  ephy_pull_refresh_handle_report (fixture->pull, "yes");

  /* The answer was for the touch before */
  ephy_pull_refresh_begin_touch (fixture->pull, TRUE);
  release (fixture);
  g_assert_cmpint (fixture->reloads, ==, 0);
  g_assert_false (priel_refresh_view_get_refreshing (fixture->view));
}

static void
test_refused (Fixture       *fixture,
              gconstpointer  data)
{
  ephy_pull_refresh_handle_report (fixture->pull, "top");
  ephy_pull_refresh_begin_touch (fixture->pull, TRUE);
  ephy_pull_refresh_handle_report (fixture->pull, "yes");
  ephy_pull_refresh_handle_report (fixture->pull, "no");
  g_assert_false (priel_refresh_view_get_enabled (fixture->view));

  release (fixture);
  g_assert_cmpint (fixture->reloads, ==, 0);
}

static void
test_not_begun (Fixture       *fixture,
                gconstpointer  data)
{
  /* A page that says nothing, for example without JavaScript */
  g_assert_false (ephy_pull_refresh_begin_touch (fixture->pull, TRUE));

  ephy_pull_refresh_handle_report (fixture->pull, "top");
  ephy_pull_refresh_handle_report (fixture->pull, "scrolled");
  g_assert_false (ephy_pull_refresh_begin_touch (fixture->pull, TRUE));

  /* A second finger ends what the first began */
  ephy_pull_refresh_handle_report (fixture->pull, "top");
  g_assert_true (ephy_pull_refresh_begin_touch (fixture->pull, TRUE));
  g_assert_false (ephy_pull_refresh_begin_touch (fixture->pull, FALSE));
  g_assert_false (priel_refresh_view_get_enabled (fixture->view));

  /* A wide window */
  ephy_pull_refresh_set_active (fixture->pull, FALSE);
  g_assert_false (ephy_pull_refresh_begin_touch (fixture->pull, TRUE));
}

static void
quit_cb (gpointer user_data)
{
  g_main_loop_quit (user_data);
}

static void
test_not_reloaded (Fixture       *fixture,
                   gconstpointer  data)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);

  ephy_pull_refresh_handle_report (fixture->pull, "top");
  ephy_pull_refresh_begin_touch (fixture->pull, TRUE);
  ephy_pull_refresh_handle_report (fixture->pull, "yes");
  release (fixture);

  /* Nothing loads, as when a filled-in form is kept */
  g_timeout_add_once (1300, quit_cb, loop);
  g_main_loop_run (loop);
  g_assert_false (priel_refresh_view_get_refreshing (fixture->view));
}

static void
test_size (Fixture       *fixture,
           gconstpointer  data)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  GtkWidget *web_view = GTK_WIDGET (ephy_pull_refresh_get_web_view (fixture->pull));
  graphene_point_t top;
  int height;

  gtk_window_present (GTK_WINDOW (fixture->window));
  g_timeout_add_once (500, quit_cb, loop);
  g_main_loop_run (loop);
  height = gtk_widget_get_height (web_view);
  g_assert_cmpint (height, >, 0);

  priel_refresh_view_set_refreshing (fixture->view, TRUE);
  g_timeout_add_once (800, quit_cb, loop);
  g_main_loop_run (loop);
  g_assert_true (gtk_widget_compute_point (web_view, GTK_WIDGET (fixture->pull), &GRAPHENE_POINT_INIT (0, 0), &top));
  g_assert_cmpfloat (top.y, >, 10);
  g_assert_cmpint (gtk_widget_get_height (web_view), ==, height);
}

int
main (int   argc,
      char *argv[])
{
  int ret;

  gtk_test_init (&argc, &argv);

  /* A page is loaded, and without a keyring that warns */
  g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);

  if (!ephy_file_helpers_init (NULL, EPHY_FILE_HELPERS_TESTING_MODE | EPHY_FILE_HELPERS_ENSURE_EXISTS, NULL))
    g_error ("Something wrong happened with ephy_file_helpers_init()");

  _ephy_shell_create_instance (EPHY_EMBED_SHELL_MODE_TEST);
  g_assert_true (g_application_register (G_APPLICATION (ephy_embed_shell_get_default ()), NULL, NULL));

  g_test_add ("/embed/ephy-pull-refresh/reload", Fixture, NULL, set_up, test_reload, tear_down);
  g_test_add ("/embed/ephy-pull-refresh/no-answer", Fixture, NULL, set_up, test_no_answer, tear_down);
  g_test_add ("/embed/ephy-pull-refresh/refused", Fixture, NULL, set_up, test_refused, tear_down);
  g_test_add ("/embed/ephy-pull-refresh/not-begun", Fixture, NULL, set_up, test_not_begun, tear_down);
  g_test_add ("/embed/ephy-pull-refresh/not-reloaded", Fixture, NULL, set_up, test_not_reloaded, tear_down);
  g_test_add ("/embed/ephy-pull-refresh/size", Fixture, NULL, set_up, test_size, tear_down);

  ret = g_test_run ();

  ephy_file_helpers_shutdown ();

  return ret;
}
