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
#include "ephy-wait.h"

#include <adwaita.h>

typedef struct {
  GtkWidget *window;
  EphyTabSwipe *swipe;
  AdwTabView *view;
  AdwTabPage *selected;
  gboolean refuse;
  int n_asked;
} Fixture;

static gboolean
close_page_cb (AdwTabView *view,
               AdwTabPage *page,
               Fixture    *fixture)
{
  fixture->n_asked++;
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

/* While the overview opens or closes, it hides this part of the selected tab and keeps a pointer to it. It shows it
 * again when it is done, which nothing else tells. */
static GtkWidget *
find_card (GtkWidget *widget)
{
  if (GTK_IS_OVERLAY (widget) && gtk_widget_has_css_class (widget, "card"))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_card (child);

    if (found)
      return found;
  }

  return NULL;
}

static gboolean
is_overview_done (Fixture *fixture)
{
  GtkWidget *thumbnail = find_thumbnail (GTK_WIDGET (fixture->swipe), fixture->selected);
  GtkWidget *card = thumbnail ? find_card (thumbnail) : NULL;

  g_assert_nonnull (card);

  return gtk_widget_get_opacity (card) == 1;
}

typedef struct {
  Fixture *fixture;
  graphene_rect_t bounds[3];
  int n_frames;
} Rest;

/* Counts the frames in which no tab moved */
static gboolean
count_still_frame_cb (GtkWidget     *widget,
                      GdkFrameClock *clock,
                      gpointer       user_data)
{
  Rest *rest = user_data;
  gboolean is_still = TRUE;

  for (guint i = 0; i < G_N_ELEMENTS (rest->bounds); i++) {
    GtkWidget *thumbnail = find_thumbnail (widget, adw_tab_view_get_nth_page (rest->fixture->view, i));
    graphene_rect_t bounds;

    if (!thumbnail || !gtk_widget_compute_bounds (thumbnail, widget, &bounds) || bounds.size.width == 0) {
      is_still = FALSE;
      continue;
    }

    is_still &= graphene_rect_equal (&bounds, &rest->bounds[i]);
    rest->bounds[i] = bounds;
  }
  rest->n_frames = is_still ? rest->n_frames + 1 : 0;

  return G_SOURCE_CONTINUE;
}

/* Until the three tabs of the overview have arrived */
static void
wait_for_rest (Fixture *fixture)
{
  Rest rest = { fixture };
  guint id = gtk_widget_add_tick_callback (GTK_WIDGET (fixture->swipe), count_still_frame_cb, &rest, NULL);

  ephy_wait_for (rest.n_frames >= 10);
  gtk_widget_remove_tick_callback (GTK_WIDGET (fixture->swipe), id);
}

/* Until the overview can do without the tab that was selected */
static void
wait_for_overview (Fixture *fixture)
{
  ephy_wait_for (is_overview_done (fixture));
  wait_for_rest (fixture);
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

  ephy_wait_for (gtk_widget_get_mapped (fixture->window) && gtk_widget_get_width (overview) > 0);

  fixture->selected = adw_tab_view_get_selected_page (fixture->view);
  adw_tab_overview_set_open (ADW_TAB_OVERVIEW (overview), TRUE);
  g_assert_false (is_overview_done (fixture));
  wait_for_overview (fixture);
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
  ephy_wait_for (adw_tab_view_get_n_pages (fixture->view) == 2);
  g_assert_true (adw_tab_view_get_nth_page (fixture->view, 0) == first);
}

static void
test_back (Fixture       *fixture,
           gconstpointer  data)
{
  GtkWidget *thumbnail = swipe (fixture, adw_tab_view_get_nth_page (fixture->view, 1), FALSE);

  ephy_wait_for (gtk_widget_get_opacity (thumbnail) == 1);
  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->view), ==, 3);
}

/* A page with a form that was filled in asks first */
static void
test_refused (Fixture       *fixture,
              gconstpointer  data)
{
  GtkWidget *thumbnail;

  fixture->refuse = TRUE;
  thumbnail = swipe (fixture, adw_tab_view_get_nth_page (fixture->view, 1), TRUE);

  ephy_wait_for (fixture->n_asked == 1);
  ephy_wait_for (gtk_widget_get_opacity (thumbnail) == 1);
  g_assert_cmpint (adw_tab_view_get_n_pages (fixture->view), ==, 3);
}

static void
test_two_in_a_row (Fixture       *fixture,
                   gconstpointer  data)
{
  AdwTabPage *last = adw_tab_view_get_nth_page (fixture->view, 2);

  swipe (fixture, adw_tab_view_get_nth_page (fixture->view, 0), TRUE);
  swipe (fixture, last, TRUE);
  ephy_wait_for (adw_tab_view_get_n_pages (fixture->view) == 1);
}

static void
test_pinned (Fixture       *fixture,
             gconstpointer  data)
{
  AdwTabPage *page = adw_tab_view_get_nth_page (fixture->view, 0);

  adw_tab_view_set_page_pinned (fixture->view, page, TRUE);
  wait_for_rest (fixture);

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
