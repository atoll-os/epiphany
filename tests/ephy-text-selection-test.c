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
#include "ephy-shell.h"
#include "ephy-text-selection.h"

typedef struct {
  GtkWidget *window;
  GtkWidget *web_view;
  EphyTextSelection *selection;
  JSCContext *context;
} Fixture;

static void
wait (guint time)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);

  g_timeout_add_once (time, (GSourceOnceFunc)g_main_loop_quit, loop);
  g_main_loop_run (loop);
}

static gboolean
count_frame_cb (GtkWidget     *widget,
                GdkFrameClock *clock,
                gpointer       n_frames)
{
  (*(int *)n_frames)++;

  return G_SOURCE_CONTINUE;
}

/* Until what was changed is laid out */
static void
wait_for_frames (GtkWidget *widget)
{
  int n_frames = 0;
  guint id = gtk_widget_add_tick_callback (widget, count_frame_cb, &n_frames, NULL);

  while (n_frames < 3)
    g_main_context_iteration (NULL, TRUE);
  gtk_widget_remove_tick_callback (widget, id);
}

/* A busy machine takes its time */
#define wait_for(condition) \
  G_STMT_START { \
    for (int i = 0; i < 100 && !(condition); i++) \
      wait (50); \
    g_assert_true (condition); \
  } G_STMT_END

static void
set_up (Fixture       *fixture,
        gconstpointer  data)
{
  GtkWidget *overlay = gtk_overlay_new ();

  fixture->context = jsc_context_new ();
  fixture->web_view = ephy_web_view_new ();
  fixture->selection = EPHY_TEXT_SELECTION (ephy_text_selection_new (EPHY_WEB_VIEW (fixture->web_view)));
  gtk_overlay_set_child (GTK_OVERLAY (overlay), fixture->web_view);
  gtk_overlay_add_overlay (GTK_OVERLAY (overlay), GTK_WIDGET (fixture->selection));

  fixture->window = gtk_window_new ();
  gtk_window_set_decorated (GTK_WINDOW (fixture->window), FALSE);
  gtk_window_set_default_size (GTK_WINDOW (fixture->window), 360, 600);
  gtk_window_set_child (GTK_WINDOW (fixture->window), overlay);
  gtk_window_present (GTK_WINDOW (fixture->window));
  wait_for_frames (fixture->window);
  ephy_text_selection_set_by_touch (fixture->selection, TRUE);
}

static void
tear_down (Fixture       *fixture,
           gconstpointer  data)
{
  gtk_window_destroy (GTK_WINDOW (fixture->window));
  g_clear_object (&fixture->context);
}

static void
say (Fixture    *fixture,
     const char *report)
{
  g_autofree char *script = g_strdup_printf ("(%s)", report);
  g_autoptr (JSCValue) value = jsc_context_evaluate (fixture->context, script, -1);

  ephy_text_selection_handle_report (fixture->selection, value);
  wait_for_frames (fixture->window);
}

#define EDGE(x, y, visible) "{ x: " #x ", y: " #y ", height: 20, visible: " #visible " }"
#define REPORT(start, end, more) "{ start: " start ", end: " end ", " more " }"

static GtkWidget *
get_child (Fixture    *fixture,
           const char *css_name,
           int         index)
{
  for (GtkWidget *child = gtk_widget_get_first_child (GTK_WIDGET (fixture->selection)); child; child = gtk_widget_get_next_sibling (child)) {
    if (strcmp (gtk_widget_get_css_name (child), css_name) == 0 && index-- == 0)
      return child;
  }

  g_assert_not_reached ();
}

static gboolean
is_shown (Fixture *fixture,
          int      handle)
{
  return gtk_widget_get_mapped (get_child (fixture, "cursor-handle", handle));
}

/* Of the drop, without the room for the finger */
static graphene_rect_t
get_place (Fixture *fixture,
           int      handle)
{
  GtkWidget *drop = gtk_widget_get_first_child (get_child (fixture, "cursor-handle", handle));
  graphene_rect_t bounds;

  g_assert_true (gtk_widget_compute_bounds (drop, GTK_WIDGET (fixture->selection), &bounds));

  return bounds;
}

static char *
list_buttons (Fixture *fixture)
{
  GtkWidget *box = gtk_popover_get_child (GTK_POPOVER (get_child (fixture, "popover", 0)));
  GString *names = g_string_new (NULL);

  for (GtkWidget *button = gtk_widget_get_first_child (box); button; button = gtk_widget_get_next_sibling (button)) {
    if (gtk_widget_get_visible (button))
      g_string_append_printf (names, "%s,", gtk_widget_get_tooltip_text (button));
  }

  return g_string_free_and_steal (names);
}

static gboolean
is_bar_shown (Fixture *fixture)
{
  return gtk_widget_get_visible (get_child (fixture, "popover", 0));
}

static void
test_touch (Fixture       *fixture,
            gconstpointer  data)
{
  graphene_rect_t place;

  g_assert_false (is_shown (fixture, 0));

  say (fixture, REPORT (EDGE (100, 200, true), EDGE (180, 200, true), ""));
  g_assert_true (is_shown (fixture, 0));
  g_assert_true (is_shown (fixture, 1));

  /* Below the line, outside of the selection */
  place = get_place (fixture, 0);
  g_assert_cmpfloat_with_epsilon (place.origin.x + place.size.width, 100, 1.5);
  g_assert_cmpfloat_with_epsilon (place.origin.y, 220, 1.5);
  place = get_place (fixture, 1);
  g_assert_cmpfloat_with_epsilon (place.origin.x, 180, 1.5);

  wait_for (is_bar_shown (fixture));

  say (fixture, "{}");
  g_assert_false (is_shown (fixture, 0));
  g_assert_false (is_shown (fixture, 1));
  wait_for (!is_bar_shown (fixture));
}

static void
test_mouse (Fixture       *fixture,
            gconstpointer  data)
{
  ephy_text_selection_set_by_touch (fixture->selection, FALSE);
  say (fixture, REPORT (EDGE (100, 200, true), EDGE (180, 200, true), ""));
  wait (400);
  g_assert_false (is_shown (fixture, 0));
  g_assert_false (is_bar_shown (fixture));

  ephy_text_selection_set_by_touch (fixture->selection, TRUE);
  say (fixture, REPORT (EDGE (100, 201, true), EDGE (180, 201, true), ""));
  g_assert_true (is_shown (fixture, 0));

  ephy_text_selection_set_by_touch (fixture->selection, FALSE);
  wait_for_frames (fixture->window);
  g_assert_false (is_shown (fixture, 0));
}

static void
test_out_of_sight (Fixture       *fixture,
                   gconstpointer  data)
{
  say (fixture, REPORT (EDGE (100, 200, false), EDGE (180, 300, true), ""));
  g_assert_false (is_shown (fixture, 0));
  g_assert_true (is_shown (fixture, 1));

  /* A page that is zoomed in is larger than the window */
  say (fixture, REPORT (EDGE (100, 200, true), EDGE (500, 200, true), ""));
  g_assert_true (is_shown (fixture, 0));
  g_assert_false (is_shown (fixture, 1));

  /* No room beside the text, but it is in sight */
  say (fixture, REPORT (EDGE (2, 200, true), EDGE (358, 200, true), ""));
  g_assert_cmpfloat (get_place (fixture, 0).origin.x, >=, 0);
  g_assert_cmpfloat (get_place (fixture, 1).origin.x + 20, <=, 361);
}

static void
test_lower_edge (Fixture       *fixture,
                 gconstpointer  data)
{
  graphene_rect_t place;

  say (fixture, REPORT (EDGE (100, 575, true), EDGE (180, 575, true), ""));
  place = get_place (fixture, 0);
  g_assert_cmpfloat_with_epsilon (place.origin.y + place.size.height, 575, 1.5);
  place = get_place (fixture, 1);
  g_assert_cmpfloat_with_epsilon (place.origin.y + place.size.height, 575, 1.5);
}

static void
test_writing_direction (Fixture       *fixture,
                        gconstpointer  data)
{
  graphene_rect_t place;

  say (fixture, "{ start: { x: 180, y: 200, height: 20, visible: true, rtl: true }, end: { x: 100, y: 200, height: 20, visible: true, rtl: true } }");
  place = get_place (fixture, 0);
  g_assert_cmpfloat_with_epsilon (place.origin.x, 180, 1.5);
  place = get_place (fixture, 1);
  g_assert_cmpfloat_with_epsilon (place.origin.x + place.size.width, 100, 1.5);
}

static void
test_zoom (Fixture       *fixture,
           gconstpointer  data)
{
  GtkSettings *settings = gtk_widget_get_settings (fixture->window);
  int dpi;

  g_object_get (settings, "gtk-xft-dpi", &dpi, NULL);

  /* 150 % text, and a page at 120 % */
  g_object_set (settings, "gtk-xft-dpi", 96 * 1024 * 3 / 2, NULL);
  webkit_web_view_set_zoom_level (WEBKIT_WEB_VIEW (fixture->web_view), 1.2);
  say (fixture, REPORT (EDGE (50, 100, true), EDGE (90, 100, true), ""));
  g_assert_cmpfloat_with_epsilon (get_place (fixture, 1).origin.x, 162, 1.5);
  g_assert_cmpfloat_with_epsilon (get_place (fixture, 1).origin.y, 216, 1.5);

  g_object_set (settings, "gtk-xft-dpi", dpi, NULL);
}

static void
test_buttons (Fixture       *fixture,
              gconstpointer  data)
{
  g_autofree char *page = NULL;
  g_autofree char *field = NULL;
  g_autofree char *password = NULL;

  say (fixture, REPORT (EDGE (100, 200, true), EDGE (180, 200, true), ""));
  page = list_buttons (fixture);
  g_assert_cmpstr (page, ==, "Copy,Select All,Search the Web,");

  say (fixture, REPORT (EDGE (100, 200, true), EDGE (180, 200, true), "editable: true"));
  field = list_buttons (fixture);
  g_assert_cmpstr (field, ==, "Cut,Copy,Paste,Select All,Search the Web,");

  say (fixture, REPORT (EDGE (100, 200, true), EDGE (180, 200, true), "editable: true, secret: true"));
  password = list_buttons (fixture);
  g_assert_cmpstr (password, ==, "Paste,Select All,");
}

/* What a page process that was taken over could say */
static void
test_nonsense (Fixture       *fixture,
               gconstpointer  data)
{
  say (fixture, "7");
  say (fixture, "{ start: 1, end: 'x' }");
  say (fixture, "{ start: {}, end: {} }");
  say (fixture, REPORT (EDGE (NaN, Infinity, true), EDGE (-1e300, 1e300, true), "dragged: {}"));
  wait (400);
  say (fixture, "{}");
}

int
main (int   argc,
      char *argv[])
{
  int ret;

  gtk_test_init (&argc, &argv);

  /* WebKit warns without a keyring */
  g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);

  if (!ephy_file_helpers_init (NULL, EPHY_FILE_HELPERS_TESTING_MODE | EPHY_FILE_HELPERS_ENSURE_EXISTS, NULL))
    g_error ("Something wrong happened with ephy_file_helpers_init()");

  _ephy_shell_create_instance (EPHY_EMBED_SHELL_MODE_TEST);
  g_assert_true (g_application_register (G_APPLICATION (ephy_embed_shell_get_default ()), NULL, NULL));

  g_test_add ("/embed/ephy-text-selection/touch", Fixture, NULL, set_up, test_touch, tear_down);
  g_test_add ("/embed/ephy-text-selection/mouse", Fixture, NULL, set_up, test_mouse, tear_down);
  g_test_add ("/embed/ephy-text-selection/out-of-sight", Fixture, NULL, set_up, test_out_of_sight, tear_down);
  g_test_add ("/embed/ephy-text-selection/lower-edge", Fixture, NULL, set_up, test_lower_edge, tear_down);
  g_test_add ("/embed/ephy-text-selection/writing-direction", Fixture, NULL, set_up, test_writing_direction, tear_down);
  g_test_add ("/embed/ephy-text-selection/zoom", Fixture, NULL, set_up, test_zoom, tear_down);
  g_test_add ("/embed/ephy-text-selection/buttons", Fixture, NULL, set_up, test_buttons, tear_down);
  g_test_add ("/embed/ephy-text-selection/nonsense", Fixture, NULL, set_up, test_nonsense, tear_down);

  ret = g_test_run ();

  ephy_file_helpers_shutdown ();

  return ret;
}
