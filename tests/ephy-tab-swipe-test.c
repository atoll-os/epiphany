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

#include "ephy-tab-swipe.h"

#include <adwaita.h>

typedef struct {
  GtkWidget *window;
  EphyTabSwipe *swipe;
  AdwTabView *view;
  gboolean refuse;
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

static gboolean
close_page_cb (AdwTabView *view,
               AdwTabPage *page,
               Fixture    *fixture)
{
  if (!fixture->refuse)
    return GDK_EVENT_PROPAGATE;

  adw_tab_view_close_page_finish (view, page, FALSE);

  return GDK_EVENT_STOP;
}

static GtkWidget *
find_thumbnail (GtkWidget  *widget,
                AdwTabPage *page)
{
  if (g_strcmp0 (gtk_widget_get_css_name (widget), "tabthumbnail") == 0) {
    g_autoptr (AdwTabPage) own = NULL;

    g_object_get (widget, "page", &own, NULL);
    if (own == page)
      return widget;
  }

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_thumbnail (child, page);

    if (found)
      return found;
  }

  return NULL;
}

static void
set_up (Fixture       *fixture,
        gconstpointer  data)
{
  GtkWidget *overview = adw_tab_overview_new ();

  fixture->view = ADW_TAB_VIEW (adw_tab_view_new ());
  g_signal_connect (fixture->view, "close-page", G_CALLBACK (close_page_cb), fixture);
  for (int i = 0; i < 3; i++)
    adw_tab_view_append (fixture->view, gtk_label_new ("page"));

  adw_tab_overview_set_view (ADW_TAB_OVERVIEW (overview), fixture->view);
  adw_tab_overview_set_child (ADW_TAB_OVERVIEW (overview), GTK_WIDGET (fixture->view));

  fixture->swipe = ephy_tab_swipe_new (ADW_TAB_OVERVIEW (overview));
  fixture->window = gtk_window_new ();
  gtk_window_set_default_size (GTK_WINDOW (fixture->window), 360, 600);
  gtk_window_set_child (GTK_WINDOW (fixture->window), GTK_WIDGET (fixture->swipe));
  gtk_window_present (GTK_WINDOW (fixture->window));

  adw_tab_overview_set_open (ADW_TAB_OVERVIEW (overview), TRUE);
  iterate (1000);
}

static void
tear_down (Fixture       *fixture,
           gconstpointer  data)
{
  gtk_window_destroy (GTK_WINDOW (fixture->window));
}

static GtkWidget *
swipe (Fixture    *fixture,
       AdwTabPage *page,
       gboolean    close_tab)
{
  GtkWidget *thumbnail = find_thumbnail (GTK_WIDGET (fixture->swipe), page);
  graphene_rect_t bounds;
  graphene_point_t center;

  g_assert_nonnull (thumbnail);
  g_assert_true (gtk_widget_compute_bounds (thumbnail, GTK_WIDGET (fixture->swipe), &bounds));
  graphene_rect_get_center (&bounds, &center);

  if (!ephy_tab_swipe_begin (fixture->swipe, center.x, center.y))
    return NULL;

  ephy_tab_swipe_move_to (fixture->swipe, -80);
  g_assert_cmpfloat (gtk_widget_get_opacity (thumbnail), ==, 0);
  ephy_tab_swipe_end (fixture->swipe, close_tab);

  return thumbnail;
}

static void
test_close (Fixture       *fixture,
            gconstpointer  data)
{
  AdwTabPage *first = adw_tab_view_get_nth_page (fixture->view, 0);
  AdwTabPage *second = adw_tab_view_get_nth_page (fixture->view, 1);

  g_assert_nonnull (swipe (fixture, second, TRUE));
  iterate (700);

  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->view), ==, 2);
  g_assert_true (adw_tab_view_get_nth_page (fixture->view, 0) == first);
}

static void
test_back (Fixture       *fixture,
           gconstpointer  data)
{
  GtkWidget *thumbnail = swipe (fixture, adw_tab_view_get_nth_page (fixture->view, 1), FALSE);

  iterate (500);
  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->view), ==, 3);
  g_assert_cmpfloat (gtk_widget_get_opacity (thumbnail), ==, 1);
}

/* A page with a form that was filled in asks first */
static void
test_refused (Fixture       *fixture,
              gconstpointer  data)
{
  GtkWidget *thumbnail;

  fixture->refuse = TRUE;
  thumbnail = swipe (fixture, adw_tab_view_get_nth_page (fixture->view, 1), TRUE);

  iterate (900);
  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->view), ==, 3);
  g_assert_cmpfloat (gtk_widget_get_opacity (thumbnail), ==, 1);
}

static void
test_two_in_a_row (Fixture       *fixture,
                   gconstpointer  data)
{
  AdwTabPage *last = adw_tab_view_get_nth_page (fixture->view, 2);

  swipe (fixture, adw_tab_view_get_nth_page (fixture->view, 0), TRUE);
  swipe (fixture, last, TRUE);
  iterate (900);

  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->view), ==, 1);
}

static void
test_pinned (Fixture       *fixture,
             gconstpointer  data)
{
  AdwTabPage *page = adw_tab_view_get_nth_page (fixture->view, 0);

  adw_tab_view_set_page_pinned (fixture->view, page, TRUE);
  iterate (500);

  g_assert_null (swipe (fixture, page, TRUE));
}

int
main (int   argc,
      char *argv[])
{
  gtk_test_init (&argc, &argv);
  adw_init ();

  g_test_add ("/src/ephy-tab-swipe/close", Fixture, NULL, set_up, test_close, tear_down);
  g_test_add ("/src/ephy-tab-swipe/back", Fixture, NULL, set_up, test_back, tear_down);
  g_test_add ("/src/ephy-tab-swipe/refused", Fixture, NULL, set_up, test_refused, tear_down);
  g_test_add ("/src/ephy-tab-swipe/two-in-a-row", Fixture, NULL, set_up, test_two_in_a_row, tear_down);
  g_test_add ("/src/ephy-tab-swipe/pinned", Fixture, NULL, set_up, test_pinned, tear_down);

  return g_test_run ();
}
