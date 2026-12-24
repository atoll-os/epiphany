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

#include "ephy-text-sheet.h"

#include <webkit/webkit.h>

typedef struct {
  const char *name;
  const char *html;
  const char *node; /* what is pressed */
  const char *text;
} TextTest;

static const TextTest text_tests[] = {
  { "paragraph", "<p id=a>High <b>tide</b> at noon.<p>Low tide", "a.firstChild", "High tide at noon." },
  { "inline", "<p id=a>High <a href='/'><b id=b>tide</b></a> at noon.<p>Low tide", "b.firstChild", "High tide at noon." },
  { "item", "<ul><li id=a>First<li>Second</ul>", "a.firstChild", "First" },
  { "cell", "<table><tr><td id=a>First<td>Second</table>", "a.firstChild", "First" },
  { "hidden", "<p id=a>High tide<span hidden> hidden</span>", "a.firstChild", "High tide" },
  { "only-text", "High tide", "document.body.firstChild", "High tide" },
  { "protected", "<p id=a style='-webkit-user-select: none'>High tide", "a.firstChild", "" },
  /* The edge of a page is not all of its text */
  { "edge", "<p>High tide", "document.body", "" },
  { "space", "<div id=a> <p>High tide</p></div>", "a.firstChild", "" },
};

typedef struct {
  GMainLoop *loop;
  char *text;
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
  answer->text = jsc_value_to_string (value);
  g_main_loop_quit (answer->loop);
}

/* What @expression is in a page, with ephy.js and the elements a and b */
static char *
evaluate (const char *body,
          const char *expression)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_autoptr (GError) error = NULL;
  g_autofree char *path = NULL;
  g_autofree char *source = NULL;
  g_autofree char *html = g_strconcat ("<!doctype html><body>", body, NULL);
  g_autofree char *script = NULL;
  Answer answer = { loop, NULL };
  GtkWidget *view = g_object_ref_sink (webkit_web_view_new ());

  path = g_test_build_filename (G_TEST_DIST, "..", "embed", "web-process-extension", "resources", "js", "ephy.js", NULL);
  g_file_get_contents (path, &source, NULL, &error);
  g_assert_no_error (error);

  g_signal_connect (view, "load-changed", G_CALLBACK (load_changed_cb), loop);
  webkit_web_view_load_html (WEBKIT_WEB_VIEW (view), html, "http://localhost/");
  g_main_loop_run (loop);

  script = g_strdup_printf ("%s\nconst [a, b] = ['a', 'b'].map (id => document.getElementById (id));\n"
                            "return %s;", source, expression);
  webkit_web_view_call_async_javascript_function (WEBKIT_WEB_VIEW (view), script, -1, NULL, NULL, NULL, NULL, called_cb, &answer);
  g_main_loop_run (loop);

  g_object_unref (view);

  return answer.text;
}

static void
test_text_around (gconstpointer data)
{
  const TextTest *test = data;
  g_autofree char *expression = g_strdup_printf ("Ephy.getTextAround (%s)", test->node);
  g_autofree char *text = evaluate (test->html, expression);

  g_assert_cmpstr (text, ==, test->text);
}

/* The limit is in the middle of a character. The length is asked for in the page: on its way to C the half would go. */
static void
test_cut (void)
{
  g_autofree char *length = evaluate ("<p id=a>x",
                                      "(a.textContent = 'x'.repeat (49999) + '\\u{1F30A}', Ephy.getTextAround (a.firstChild).length)");

  g_assert_cmpstr (length, ==, "49999");
}

static void
test_half (void)
{
  g_autofree char *text = evaluate ("<p id=a>x",
                                    "(a.textContent = 'High \\uD83C tide \\u{1F30A}', Ephy.getTextAround (a.firstChild))");

  g_assert_cmpstr (text, ==, "High \357\277\275 tide \360\237\214\212");
}

static GtkWidget *
find_widget (GtkWidget *widget,
             GType      type,
             const char *css_class)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type) && (!css_class || gtk_widget_has_css_class (widget, css_class)))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_widget (child, type, css_class);

    if (found)
      return found;
  }

  return NULL;
}

static void
read_cb (GObject      *source,
         GAsyncResult *result,
         gpointer      user_data)
{
  Answer *answer = user_data;
  g_autoptr (GError) error = NULL;

  answer->text = gdk_clipboard_read_text_finish (GDK_CLIPBOARD (source), result, &error);
  g_assert_no_error (error);
  g_main_loop_quit (answer->loop);
}

static void
closed_cb (gboolean *closed)
{
  *closed = TRUE;
}

static void
test_copy (void)
{
  const struct {
    int start;
    int end;
    const char *text;
  } parts[] = {
    { 0, 0, "High tide" },
    { 5, 9, "tide" },
  };
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  GtkWidget *window = adw_window_new ();

  gtk_window_set_default_size (GTK_WINDOW (window), 360, 600);
  adw_window_set_content (ADW_WINDOW (window), gtk_label_new ("page"));
  gtk_window_present (GTK_WINDOW (window));

  for (guint i = 0; i < G_N_ELEMENTS (parts); i++) {
    AdwDialog *sheet = ephy_text_sheet_new ("High tide");
    GtkTextBuffer *buffer = gtk_text_view_get_buffer (GTK_TEXT_VIEW (find_widget (adw_dialog_get_child (sheet), GTK_TYPE_TEXT_VIEW, NULL)));
    g_autofree char *text = NULL;
    Answer answer = { loop, NULL };
    gboolean closed = FALSE;
    GtkTextIter start;
    GtkTextIter end;

    adw_dialog_present (sheet, window);

    g_assert_false (gtk_text_buffer_get_has_selection (buffer));
    gtk_text_buffer_get_iter_at_offset (buffer, &start, parts[i].start);
    gtk_text_buffer_get_iter_at_offset (buffer, &end, parts[i].end);
    gtk_text_buffer_select_range (buffer, &start, &end);

    g_signal_connect_swapped (sheet, "closed", G_CALLBACK (closed_cb), &closed);
    g_signal_emit_by_name (find_widget (adw_dialog_get_child (sheet), GTK_TYPE_BUTTON, "suggested-action"), "clicked");
    while (!closed)
      g_main_context_iteration (NULL, TRUE);

    gdk_clipboard_read_text_async (gtk_widget_get_clipboard (window), NULL, read_cb, &answer);
    g_main_loop_run (loop);
    text = answer.text;
    g_assert_cmpstr (text, ==, parts[i].text);
  }

  gtk_window_destroy (GTK_WINDOW (window));
}

static void
test_context_menu (void)
{
  g_autoptr (WebKitContextMenu) menu = webkit_context_menu_new ();
  g_autofree char *text = NULL;

  /* The extension did not answer */
  g_assert_null (webkit_context_menu_get_user_data (menu));
  g_assert_null (ephy_text_sheet_get_context_menu_text (menu));

  webkit_context_menu_set_user_data (menu, g_variant_new_parsed ("{'SelectedText': <''>}"));
  g_assert_null (ephy_text_sheet_get_context_menu_text (menu));

  webkit_context_menu_set_user_data (menu, g_variant_new_parsed ("{'Text': <'High tide'>}"));
  text = ephy_text_sheet_get_context_menu_text (menu);
  g_assert_cmpstr (text, ==, "High tide");
}

int
main (int   argc,
      char *argv[])
{
  gtk_test_init (&argc, &argv);
  adw_init ();

  for (guint i = 0; i < G_N_ELEMENTS (text_tests); i++) {
    g_autofree char *path = g_strconcat ("/src/ephy-text-sheet/around/", text_tests[i].name, NULL);

    g_test_add_data_func (path, &text_tests[i], test_text_around);
  }
  g_test_add_func ("/src/ephy-text-sheet/cut", test_cut);
  g_test_add_func ("/src/ephy-text-sheet/half", test_half);
  g_test_add_func ("/src/ephy-text-sheet/copy", test_copy);
  g_test_add_func ("/src/ephy-text-sheet/context-menu", test_context_menu);

  return g_test_run ();
}
