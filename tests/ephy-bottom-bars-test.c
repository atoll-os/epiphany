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

#include "ephy-bottom-bars.h"

#include <adwaita.h>

#define WIDTH 360
#define BARS_HEIGHT 100

typedef struct {
  GtkWidget *window;
  EphyBottomBars *bars;
  GtkWidget *header;
  AdwTabView *tab_view;
} Fixture;

static void
iterate (guint milliseconds)
{
  gint64 end = g_get_monotonic_time () + milliseconds * 1000;

  while (g_get_monotonic_time () < end) {
    if (!g_main_context_iteration (NULL, FALSE))
      g_usleep (1000);
  }
}

static int
get_height (Fixture *fixture)
{
  int natural;

  gtk_widget_measure (GTK_WIDGET (fixture->bars), GTK_ORIENTATION_VERTICAL, WIDTH,
                      NULL, &natural, NULL, NULL);

  return natural;
}

static void
set_up (Fixture       *fixture,
        gconstpointer  data)
{
  GtkWidget *view = adw_toolbar_view_new ();
  GtkWidget *header = gtk_entry_new ();
  GtkWidget *buttons = gtk_button_new_with_label ("buttons");

  gtk_widget_set_size_request (header, -1, BARS_HEIGHT / 2);
  gtk_widget_set_size_request (buttons, -1, BARS_HEIGHT / 2);

  fixture->tab_view = ADW_TAB_VIEW (adw_tab_view_new ());
  for (int i = 0; i < 3; i++)
    adw_tab_view_append (fixture->tab_view, gtk_label_new ("page"));

  fixture->header = header;
  fixture->bars = ephy_bottom_bars_new ();
  ephy_bottom_bars_set_header (fixture->bars, header);
  ephy_bottom_bars_set_action_bar (fixture->bars, buttons);
  ephy_bottom_bars_set_tab_view (fixture->bars, fixture->tab_view);

  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (view), GTK_WIDGET (fixture->tab_view));
  adw_toolbar_view_add_bottom_bar (ADW_TOOLBAR_VIEW (view), GTK_WIDGET (fixture->bars));

  fixture->window = gtk_window_new ();
  gtk_widget_set_direction (GTK_WIDGET (fixture->bars), GPOINTER_TO_INT (data));
  gtk_window_set_default_size (GTK_WINDOW (fixture->window), WIDTH, 600);
  gtk_window_set_child (GTK_WINDOW (fixture->window), view);
  gtk_window_present (GTK_WINDOW (fixture->window));

  for (int i = 0; i < 100 && gtk_widget_get_width (GTK_WIDGET (fixture->bars)) == 0; i++)
    iterate (20);

  g_assert_cmpint (gtk_widget_get_width (GTK_WIDGET (fixture->bars)), >, 0);
}

static void
tear_down (Fixture       *fixture,
           gconstpointer  data)
{
  gtk_window_destroy (GTK_WINDOW (fixture->window));
}

static void
test_scroll (Fixture       *fixture,
             gconstpointer  data)
{
  int collapsed;

  g_assert_cmpint (get_height (fixture), ==, BARS_HEIGHT);
  g_assert_true (ephy_bottom_bars_get_revealed (fixture->bars));

  /* The page gets its new height with the first step, and keeps it */
  ephy_bottom_bars_scroll_by (fixture->bars, 10);
  collapsed = get_height (fixture);
  g_assert_cmpint (collapsed, >, 0);
  g_assert_cmpint (collapsed, <, BARS_HEIGHT / 2);
  ephy_bottom_bars_scroll_by (fixture->bars, 40);
  g_assert_cmpint (get_height (fixture), ==, collapsed);

  /* Going on after the finger is gone */
  ephy_bottom_bars_scroll_end (fixture->bars);
  iterate (500);
  g_assert_cmpint (get_height (fixture), ==, collapsed);

  /* Back up, only half the way: the direction counts */
  ephy_bottom_bars_scroll_by (fixture->bars, -20);
  g_assert_false (ephy_bottom_bars_get_revealed (fixture->bars));
  ephy_bottom_bars_scroll_end (fixture->bars);
  iterate (500);
  g_assert_true (ephy_bottom_bars_get_revealed (fixture->bars));
  g_assert_cmpint (get_height (fixture), ==, BARS_HEIGHT);
}

static void
test_page_that_fits (Fixture       *fixture,
                     gconstpointer  data)
{
  ephy_bottom_bars_set_can_hide (fixture->bars, FALSE);
  ephy_bottom_bars_scroll_by (fixture->bars, BARS_HEIGHT);
  g_assert_true (ephy_bottom_bars_get_revealed (fixture->bars));

  /* The answer can come when the bars are on their way already */
  ephy_bottom_bars_set_can_hide (fixture->bars, TRUE);
  ephy_bottom_bars_scroll_by (fixture->bars, 20);
  g_assert_false (ephy_bottom_bars_get_revealed (fixture->bars));
  ephy_bottom_bars_set_can_hide (fixture->bars, FALSE);
  iterate (500);
  g_assert_true (ephy_bottom_bars_get_revealed (fixture->bars));
}

static void
test_tab_change_reveals (Fixture       *fixture,
                         gconstpointer  data)
{
  ephy_bottom_bars_scroll_by (fixture->bars, BARS_HEIGHT);
  g_assert_false (ephy_bottom_bars_get_revealed (fixture->bars));

  adw_tab_view_select_next_page (fixture->tab_view);
  iterate (500);
  g_assert_true (ephy_bottom_bars_get_revealed (fixture->bars));
}

static void
test_address (Fixture       *fixture,
              gconstpointer  data)
{
  static const struct {
    const char *address;
    const char *shown;
  } tests[] = {
    { "https://example.org/a?b#c", "example.org" },
    { "https://example.org:8443/", "example.org" },
    { "https://bank.example@example.org/", "example.org" },
    { "https://b\303\274sum.example/", "b\303\274sum.example" },
    { "ephy-reader:https://example.org/a", "example.org" },
    /* GUri does not parse these, and the end is what the page wants to be seen */
    { "https://example.org/%FF/bank.example", "example.org" },
    { "https://example.org/?%FF=bank.example", "example.org" },
    { "https://example.org/#%FF/bank.example", "example.org" },
    { "data:text/html,\nbank.example", "data:" },
    { "about:blank", "about:" },
    { NULL, "" },
  };
  GtkWidget *button = gtk_widget_get_first_child (GTK_WIDGET (fixture->bars));
  GtkLabel *label = GTK_LABEL (gtk_button_get_child (GTK_BUTTON (button)));

  for (guint i = 0; i < G_N_ELEMENTS (tests); i++) {
    ephy_bottom_bars_set_address (fixture->bars, tests[i].address);
    g_assert_cmpstr (gtk_label_get_label (label), ==, tests[i].shown);
  }
}

static void
test_reveal_keeps_focus (Fixture       *fixture,
                         gconstpointer  data)
{
  GtkWidget *focus;

  ephy_bottom_bars_scroll_by (fixture->bars, BARS_HEIGHT);
  iterate (200);
  g_assert_false (gtk_widget_get_mapped (fixture->header));

  /* Like Ctrl+L: the address gets the focus before the bars are back */
  ephy_bottom_bars_reveal (fixture->bars);
  g_assert_true (gtk_widget_grab_focus (fixture->header));
  /* A layout can come before the first step of the animation */
  gtk_widget_queue_allocate (GTK_WIDGET (fixture->bars));
  gtk_widget_allocate (GTK_WIDGET (fixture->bars),
                       gtk_widget_get_width (GTK_WIDGET (fixture->bars)),
                       gtk_widget_get_height (GTK_WIDGET (fixture->bars)), -1, NULL);
  iterate (500);

  focus = gtk_window_get_focus (GTK_WINDOW (fixture->window));
  g_assert_nonnull (focus);
  g_assert_true (gtk_widget_is_ancestor (focus, fixture->header));
  g_assert_true (ephy_bottom_bars_get_revealed (fixture->bars));
}

static int
swipe (Fixture  *fixture,
       double    offset,
       gboolean  switch_tab)
{
  ephy_bottom_bars_swipe_to (fixture->bars, offset);
  ephy_bottom_bars_swipe_end (fixture->bars, switch_tab);
  iterate (500);

  return adw_tab_view_get_page_position (fixture->tab_view,
                                         adw_tab_view_get_selected_page (fixture->tab_view));
}

static void
test_swipe (Fixture       *fixture,
            gconstpointer  data)
{
  int next = GPOINTER_TO_INT (data) == GTK_TEXT_DIR_RTL ? 200 : -200;

  g_assert_cmpint (swipe (fixture, next, FALSE), ==, 0);
  g_assert_cmpint (swipe (fixture, -next, TRUE), ==, 0);
  g_assert_cmpint (swipe (fixture, next, TRUE), ==, 1);
  g_assert_cmpint (swipe (fixture, next, TRUE), ==, 2);
  g_assert_cmpint (swipe (fixture, next, TRUE), ==, 2);
  g_assert_cmpint (swipe (fixture, -next, TRUE), ==, 1);
}

static void
test_swipe_closed_tab (Fixture       *fixture,
                       gconstpointer  data)
{
  AdwTabPage *page = adw_tab_view_get_nth_page (fixture->tab_view, 1);

  ephy_bottom_bars_swipe_to (fixture->bars, -200);
  adw_tab_view_close_page (fixture->tab_view, page);
  ephy_bottom_bars_swipe_end (fixture->bars, TRUE);
  iterate (500);

  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->tab_view), ==, 2);
  g_assert_nonnull (adw_tab_view_get_selected_page (fixture->tab_view));
}

static void
test_typing (Fixture       *fixture,
             gconstpointer  data)
{
  int collapsed;

  /* In the address: only the buttons go away, and it keeps the focus */
  gtk_widget_grab_focus (fixture->header);
  ephy_bottom_bars_set_typing (fixture->bars, TRUE, TRUE);
  iterate (500);
  g_assert_cmpint (get_height (fixture), ==, BARS_HEIGHT / 2);
  g_assert_true (gtk_widget_is_focus (GTK_WIDGET (gtk_editable_get_delegate (GTK_EDITABLE (fixture->header)))));

  /* In the page, also one that is too short to scroll */
  ephy_bottom_bars_set_can_hide (fixture->bars, FALSE);
  ephy_bottom_bars_set_typing (fixture->bars, TRUE, FALSE);
  iterate (500);
  collapsed = get_height (fixture);
  g_assert_cmpint (collapsed, >, 0);
  g_assert_cmpint (collapsed, <, BARS_HEIGHT / 2);
  ephy_bottom_bars_set_can_hide (fixture->bars, FALSE);
  iterate (500);
  g_assert_cmpint (get_height (fixture), ==, collapsed);

  /* The address can be had back, still without the buttons */
  ephy_bottom_bars_reveal (fixture->bars);
  iterate (500);
  g_assert_cmpint (get_height (fixture), ==, BARS_HEIGHT / 2);

  ephy_bottom_bars_set_typing (fixture->bars, FALSE, FALSE);
  iterate (500);
  g_assert_cmpint (get_height (fixture), ==, BARS_HEIGHT);
}

int
main (int   argc,
      char *argv[])
{
  gpointer ltr = GINT_TO_POINTER (GTK_TEXT_DIR_LTR);
  gpointer rtl = GINT_TO_POINTER (GTK_TEXT_DIR_RTL);

  gtk_test_init (&argc, &argv);
  adw_init ();

  g_test_add ("/src/ephy-bottom-bars/scroll", Fixture, ltr, set_up, test_scroll, tear_down);
  g_test_add ("/src/ephy-bottom-bars/page-that-fits", Fixture, ltr, set_up, test_page_that_fits, tear_down);
  g_test_add ("/src/ephy-bottom-bars/tab-change-reveals", Fixture, ltr, set_up, test_tab_change_reveals, tear_down);
  g_test_add ("/src/ephy-bottom-bars/address", Fixture, ltr, set_up, test_address, tear_down);
  g_test_add ("/src/ephy-bottom-bars/reveal-keeps-focus", Fixture, ltr, set_up, test_reveal_keeps_focus, tear_down);
  g_test_add ("/src/ephy-bottom-bars/typing", Fixture, ltr, set_up, test_typing, tear_down);
  g_test_add ("/src/ephy-bottom-bars/swipe", Fixture, ltr, set_up, test_swipe, tear_down);
  g_test_add ("/src/ephy-bottom-bars/swipe-rtl", Fixture, rtl, set_up, test_swipe, tear_down);
  g_test_add ("/src/ephy-bottom-bars/swipe-closed-tab", Fixture, ltr, set_up, test_swipe_closed_tab, tear_down);

  return g_test_run ();
}
