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
#include "ephy-snapshot-service.h"

#include "ephy-file-helpers.h"
#include "ephy-shell.h"

#include <webkit/webkit.h>

typedef struct {
  GMainLoop *loop;
  char *path;
} Snapshot;

static void
snapshot_cb (GObject      *source,
             GAsyncResult *result,
             gpointer      user_data)
{
  Snapshot *snapshot = user_data;
  g_autoptr (GError) error = NULL;

  snapshot->path = ephy_snapshot_service_get_snapshot_path_finish (EPHY_SNAPSHOT_SERVICE (source), result, &error);
  g_assert_no_error (error);
  g_main_loop_quit (snapshot->loop);
}

static void
load_changed_cb (WebKitWebView   *view,
                 WebKitLoadEvent  event,
                 GMainLoop       *loop)
{
  if (event == WEBKIT_LOAD_FINISHED)
    g_main_loop_quit (loop);
}

static GdkPixbuf *
take_thumbnail (int         width,
                int         page_height,
                const char *uri)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_autofree char *html = NULL;
  g_autoptr (GdkPixbuf) pixbuf = NULL;
  g_autoptr (GError) error = NULL;
  GtkWidget *window = gtk_window_new ();
  GtkWidget *view = webkit_web_view_new ();
  Snapshot snapshot = { loop, NULL };

  /* A red square over half of the width */
  html = g_strdup_printf ("<!DOCTYPE html><body style='margin:0;height:%dpx'>"
                          "<div style='width:50vw;height:50vw;background:#f00'></div>", page_height);

  gtk_window_set_decorated (GTK_WINDOW (window), FALSE);
  gtk_window_set_default_size (GTK_WINDOW (window), width, 300);
  gtk_window_set_child (GTK_WINDOW (window), view);
  gtk_window_present (GTK_WINDOW (window));

  g_signal_connect (view, "load-changed", G_CALLBACK (load_changed_cb), loop);
  webkit_web_view_load_html (WEBKIT_WEB_VIEW (view), html, uri);
  g_main_loop_run (loop);

  ephy_snapshot_service_get_snapshot_path_async (ephy_snapshot_service_get_default (),
                                                 WEBKIT_WEB_VIEW (view), NULL, snapshot_cb, &snapshot);
  g_main_loop_run (loop);

  pixbuf = gdk_pixbuf_new_from_file (snapshot.path, &error);
  g_assert_no_error (error);
  g_free (snapshot.path);
  gtk_window_destroy (GTK_WINDOW (window));

  return g_steal_pointer (&pixbuf);
}

static gboolean
is_red (GdkPixbuf *pixbuf,
        int        x,
        int        y)
{
  const guchar *pixel = gdk_pixbuf_read_pixels (pixbuf) +
                        y * gdk_pixbuf_get_rowstride (pixbuf) + x * gdk_pixbuf_get_n_channels (pixbuf);

  return pixel[0] > 200 && pixel[1] < 50 && pixel[2] < 50;
}

static void
assert_square (GdkPixbuf *pixbuf)
{
  int half = EPHY_THUMBNAIL_WIDTH / 2;

  g_assert_cmpint (gdk_pixbuf_get_width (pixbuf), ==, EPHY_THUMBNAIL_WIDTH);
  g_assert_true (is_red (pixbuf, half - 15, half - 15));
  g_assert_false (is_red (pixbuf, half + 15, half - 15));
  g_assert_false (is_red (pixbuf, half - 15, half + 15));
}

static void
test_long_page (void)
{
  g_autoptr (GdkPixbuf) narrow = take_thumbnail (360, 3000, "http://localhost/narrow");
  g_autoptr (GdkPixbuf) wide = take_thumbnail (900, 3000, "http://localhost/wide");

  assert_square (narrow);
  g_assert_cmpint (gdk_pixbuf_get_height (narrow), ==, EPHY_THUMBNAIL_HEIGHT);
  assert_square (wide);
  g_assert_cmpint (gdk_pixbuf_get_height (wide), ==, EPHY_THUMBNAIL_HEIGHT);
}

static void
test_short_page (void)
{
  g_autoptr (GdkPixbuf) pixbuf = take_thumbnail (500, 280, "http://localhost/short");

  assert_square (pixbuf);
  g_assert_cmpint (gdk_pixbuf_get_height (pixbuf), <, EPHY_THUMBNAIL_HEIGHT);
}

int
main (int   argc,
      char *argv[])
{
  int ret;

  gtk_test_init (&argc, &argv);

  /* Pages warn without a keyring */
  g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);

  if (!ephy_file_helpers_init (NULL, EPHY_FILE_HELPERS_TESTING_MODE | EPHY_FILE_HELPERS_ENSURE_EXISTS, NULL))
    g_error ("Something wrong happened with ephy_file_helpers_init()");

  _ephy_shell_create_instance (EPHY_EMBED_SHELL_MODE_TEST);
  g_assert_true (g_application_register (G_APPLICATION (ephy_embed_shell_get_default ()), NULL, NULL));

  g_test_add_func ("/lib/ephy-snapshot-service/long-page", test_long_page);
  g_test_add_func ("/lib/ephy-snapshot-service/short-page", test_short_page);

  ret = g_test_run ();

  ephy_file_helpers_shutdown ();

  return ret;
}
