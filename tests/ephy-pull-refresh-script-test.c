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

/* pull_refresh.js, in a page of its own and with touches made up by the page */

#include "config.h"

#include <gtk/gtk.h>
#include <webkit/webkit.h>

typedef struct {
  const char *name;
  const char *style;    /* of the element that is touched */
  const char *content;  /* of that element */
  const char *page;     /* further markup */
  const char *script;   /* runs in the page; touch (name, prevent, fingers) */
  const char *reports;
} PullTest;

#define TALL "<p style='height: 900px'>x</p>"

static const PullTest pull_tests[] = {
  { "plain", "", "", "", "touch ('start'); touch ('move')", "yes" },
  /* Only the first of the same answers is worth a message */
  { "many-moves", "", "", "", "touch ('start'); touch ('move'); touch ('move')", "yes" },
  { "not-asked", "", "", "", "touch ('start')", "" },
  { "answered-before", "", "", "", "touch ('start'); touch ('move'); await rest (); touch ('start')", "yes yes" },
  { "start-handled", "", "", "", "touch ('start', true); touch ('move')", "no" },
  { "move-handled", "", "", "", "touch ('start'); touch ('move', true); touch ('move')", "no" },
  { "handled-before", "", "", "", "touch ('start'); touch ('move', true); await rest (); touch ('start')", "no no" },
  /* As a long press that selects text does */
  { "refused", "", "", "", "touch ('start'); pull.refuse (); touch ('move')", "no" },
  { "two-fingers", "", "", "", "touch ('start'); touch ('move'); await rest (); touch ('start', false, 2); touch ('move', false, 2)", "yes no" },
  { "inner-scroller", "height: 100px; overflow: auto", TALL, "", "touch ('start'); touch ('move')", "no" },
  { "inner-that-fits", "height: 100px; overflow: auto", "", "", "touch ('start'); touch ('move')", "yes" },
  { "inside-scroller", "height: 900px", "", "<style>main { height: 100px; overflow-y: scroll }</style>", "touch ('start'); touch ('move')", "no" },
  { "body-scroller", "height: 900px", "", "<style>html, body { height: 100%; overflow: auto }</style>", "touch ('start'); touch ('move')", "no" },
  { "body-overflow", "height: 900px", "", "<style>html, body { height: 100% } body { overflow: auto }</style>", "touch ('start'); touch ('move')", "yes" },
  { "touch-action-none", "touch-action: none", "", "", "touch ('start'); touch ('move')", "no" },
  { "touch-action-pan-x", "touch-action: pan-x", "", "", "touch ('start'); touch ('move')", "no" },
  { "touch-action-pan-y", "touch-action: pan-y", "", "", "touch ('start'); touch ('move')", "yes" },
  { "overscroll-contain", "overscroll-behavior: contain", "", "", "touch ('start'); touch ('move')", "no" },
  { "overscroll-none", "", "", "<style>html { overscroll-behavior-y: none }</style>", "touch ('start'); touch ('move')", "no" },
  { "canvas", "", "", "", "element = main.appendChild (document.createElement ('canvas')); touch ('start'); touch ('move')", "no" },
  { "scrolled", "", "", TALL, "scrollTo (0, 200); await rest (400); touch ('start'); touch ('move')", "no" },
  /* Still being flicked there, and then resting */
  { "just-at-top", "", "", TALL, "scrollTo (0, 200); await rest (); scrollTo (0, 0); await rest (); touch ('start'); touch ('move')", "no" },
  { "back-at-top", "", "", TALL, "scrollTo (0, 200); await rest (); scrollTo (0, 0); await rest (400); touch ('start'); touch ('move')", "yes" },
};

typedef struct {
  GMainLoop *loop;
  char *result;
} Answer;

static void
load_changed_cb (WebKitWebView   *view,
                 WebKitLoadEvent  load_event,
                 GMainLoop       *loop)
{
  if (load_event == WEBKIT_LOAD_FINISHED)
    g_main_loop_quit (loop);
}

static void
called_cb (GObject      *source,
           GAsyncResult *result,
           gpointer      user_data)
{
  Answer *answer = user_data;
  g_autoptr (GError) error = NULL;
  g_autoptr (JSCValue) value = NULL;

  value = webkit_web_view_call_async_javascript_function_finish (WEBKIT_WEB_VIEW (source), result, &error);
  g_assert_no_error (error);
  answer->result = jsc_value_to_string (value);
  g_main_loop_quit (answer->loop);
}

static void
test_pull (gconstpointer data)
{
  const PullTest *test = data;
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_autoptr (GError) error = NULL;
  g_autofree char *path = NULL;
  g_autofree char *source = NULL;
  g_autofree char *html = NULL;
  g_autofree char *script = NULL;
  g_autofree char *result = NULL;
  Answer answer = { loop, NULL };
  GtkWidget *window = gtk_window_new ();
  GtkWidget *view = webkit_web_view_new ();

  path = g_test_build_filename (G_TEST_DIST, "..", "embed", "web-process-extension", "resources", "js", "pull_refresh.js", NULL);
  g_file_get_contents (path, &source, NULL, &error);
  g_assert_no_error (error);

  gtk_window_set_default_size (GTK_WINDOW (window), 360, 600);
  gtk_window_set_child (GTK_WINDOW (window), view);
  gtk_window_present (GTK_WINDOW (window));

  html = g_strdup_printf ("<!doctype html><body><main><div id='element' style='%s'>x%s</div></main>%s",
                          test->style, test->content, test->page);
  g_signal_connect (view, "load-changed", G_CALLBACK (load_changed_cb), loop);
  webkit_web_view_load_html (WEBKIT_WEB_VIEW (view), html, "http://localhost/");
  g_main_loop_run (loop);

  script = g_strdup_printf ("%s\n"
                            "const reports = [];\n"
                            "const main = document.querySelector ('main');\n"
                            "let element = document.getElementById ('element');\n"
                            "const rest = (time = 100) => new Promise (resolve => setTimeout (resolve, time));\n"
                            "const touch = (name, prevent = false, fingers = 1) => {\n"
                            /* TouchEvent has no constructor in WebKitGTK */
                            "  const event = new Event ('touch' + name, { bubbles: true, cancelable: true, composed: true });\n"
                            "  Object.defineProperty (event, 'touches', { value: { length: fingers } });\n"
                            "  if (prevent)\n"
                            "    element.addEventListener ('touch' + name, event => event.preventDefault (), { once: true, passive: false });\n"
                            "  element.dispatchEvent (event);\n"
                            "};\n"
                            "const pull = new EphyPullRefresh (report => reports.push (report));\n"
                            "%s;\n"
                            "await rest ();\n"
                            "return reports.join (' ');",
                            source, test->script);
  webkit_web_view_call_async_javascript_function (WEBKIT_WEB_VIEW (view), script, -1, NULL, NULL, NULL, NULL, called_cb, &answer);
  g_main_loop_run (loop);

  result = answer.result;
  g_assert_cmpstr (result, ==, test->reports);

  gtk_window_destroy (GTK_WINDOW (window));
}

int
main (int   argc,
      char *argv[])
{
  gtk_test_init (&argc, &argv);

  for (guint i = 0; i < G_N_ELEMENTS (pull_tests); i++) {
    g_autofree char *path = g_strconcat ("/embed/pull-refresh-script/", pull_tests[i].name, NULL);

    g_test_add_data_func (path, &pull_tests[i], test_pull);
  }

  return g_test_run ();
}
