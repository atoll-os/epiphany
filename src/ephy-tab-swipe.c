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

/**
 * EphyTabSwipe:
 *
 * Closes a tab in the tab overview with a quick swipe to the side.
 *
 * AdwTabOverview has no such gesture, and moves a tab to another place when it
 * is dragged. A finger that rests on the tab first still does that.
 *
 * The overview shows its thumbnails in private widgets. They are found by their
 * CSS name and their property "page"; when a later libadwaita has neither, the
 * swipe does nothing and the button on the thumbnail closes the tab as always.
 *
 * While the overview opens or closes it keeps a pointer to the thumbnail of the
 * selected tab, also when that is gone, and then writes to it at the end. So no
 * tab is closed until then, see ephy_tab_swipe_defer_close().
 */

#define ANIMATION_DURATION 200
/* A little longer than the overview takes to open or close, which it does not tell */
#define OVERVIEW_DURATION 450
/* Not more than GTK's: beyond that the overview takes the tab along */
#define THRESHOLD 8
/* The time after which a finger that rests moves the tab to another place */
#define REST_TIME (300 * 1000)
#define CLOSE_DISTANCE 0.4
#define FLICK_DISTANCE 40
#define FLICK_TIME (300 * 1000)

struct _EphyTabSwipe {
  GtkWidget parent_instance;

  AdwTabOverview *overview;
  gboolean enabled;

  GtkWidget *thumbnail;
  AdwTabPage *page;
  GdkPaintable *picture;
  graphene_rect_t bounds;
  double offset;
  gboolean close_tab;
  AdwAnimation *animation;

  gint64 start_time;

  /* Runs as long as the one of the overview */
  AdwAnimation *overview_animation;
  GPtrArray *deferred_pages;
  guint deferred_id;
};

G_DEFINE_FINAL_TYPE (EphyTabSwipe, ephy_tab_swipe, GTK_TYPE_WIDGET)

static void
set_offset (double        offset,
            EphyTabSwipe *self)
{
  self->offset = offset;
  gtk_widget_queue_draw (GTK_WIDGET (self));
}

static void
reset (EphyTabSwipe *self)
{
  if (self->thumbnail)
    gtk_widget_set_opacity (self->thumbnail, 1);

  g_clear_weak_pointer (&self->thumbnail);
  g_clear_weak_pointer (&self->page);
  g_clear_object (&self->picture);
  self->close_tab = FALSE;
  set_offset (0, self);
}

/* The page can have been closed or moved to another window in the meantime */
static gboolean
has_page (AdwTabView *view,
          AdwTabPage *page)
{
  for (int i = 0; i < adw_tab_view_get_n_pages (view); i++) {
    if (adw_tab_view_get_nth_page (view, i) == page)
      return TRUE;
  }

  return FALSE;
}

static void
overview_open_changed_cb (EphyTabSwipe *self)
{
  /* It moves again, so what waits has to wait for longer */
  g_clear_handle_id (&self->deferred_id, g_source_remove);
  adw_animation_play (self->overview_animation);
}

static void
close_deferred_pages (EphyTabSwipe *self)
{
  g_autoptr (GPtrArray) pages = g_steal_pointer (&self->deferred_pages);
  g_autoptr (AdwTabView) view = NULL;
  g_autoptr (GtkWidget) overview = GTK_WIDGET (g_object_ref (self->overview));

  self->deferred_id = 0;
  self->deferred_pages = g_ptr_array_new_with_free_func (g_object_unref);
  g_set_object (&view, adw_tab_overview_get_view (self->overview));

  /* The window can go away with its last tab */
  for (guint i = 0; view && i < pages->len; i++) {
    AdwTabPage *page = pages->pdata[i];

    if (!has_page (view, page))
      continue;

    /* Ask again from the beginning, unless the window goes away */
    adw_tab_view_close_page_finish (view, page, FALSE);
    if (gtk_widget_get_mapped (overview))
      adw_tab_view_close_page (view, page);
  }
}

static gboolean
close_deferred_pages_cb (EphyTabSwipe *self)
{
  close_deferred_pages (self);

  return G_SOURCE_REMOVE;
}

static void
overview_animation_done_cb (EphyTabSwipe *self)
{
  /* When a frame takes long both animations end in the same one, and the overview may be the second */
  if (self->deferred_pages->len > 0 && !self->deferred_id)
    self->deferred_id = g_idle_add_full (G_PRIORITY_DEFAULT, G_SOURCE_FUNC (close_deferred_pages_cb), self, NULL);
}

static void
animation_done_cb (EphyTabSwipe *self)
{
  AdwTabView *view = adw_tab_overview_get_view (self->overview);

  if (!self->close_tab || !self->page || !view) {
    reset (self);
    return;
  }

  self->close_tab = FALSE;

  if (has_page (view, self->page)) {
    AdwTabPage *page = g_object_ref (self->page);

    adw_tab_view_close_page (view, page);
    g_object_unref (page);
  }

  /* The thumbnail stays when there is a question about a form first */
  if (self->page && self->thumbnail) {
    adw_timed_animation_set_value_from (ADW_TIMED_ANIMATION (self->animation), self->offset);
    adw_timed_animation_set_value_to (ADW_TIMED_ANIMATION (self->animation), 0);
    adw_animation_play (self->animation);
    return;
  }

  reset (self);
}

static GtkWidget *
find_thumbnail (EphyTabSwipe *self,
                double        x,
                double        y)
{
  GtkWidget *widget = gtk_widget_pick (GTK_WIDGET (self), x, y, GTK_PICK_DEFAULT);

  while (widget && widget != GTK_WIDGET (self)) {
    if (g_strcmp0 (gtk_widget_get_css_name (widget), "tabthumbnail") == 0) {
      GParamSpec *pspec = g_object_class_find_property (G_OBJECT_GET_CLASS (widget), "page");

      return pspec && g_type_is_a (pspec->value_type, ADW_TYPE_TAB_PAGE) ? widget : NULL;
    }

    widget = gtk_widget_get_parent (widget);
  }

  return NULL;
}

static void
drag_begin_cb (EphyTabSwipe *self,
               double        x,
               double        y,
               GtkGesture   *gesture)
{
  self->start_time = g_get_monotonic_time ();

  if (!self->enabled || !adw_tab_overview_get_open (self->overview) || !find_thumbnail (self, x, y))
    gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_DENIED);
}

static void
drag_update_cb (EphyTabSwipe *self,
                double        dx,
                double        dy,
                GtkGesture   *gesture)
{
  if (!self->picture) {
    double x, y;

    if (ABS (dx) < THRESHOLD && ABS (dy) < THRESHOLD)
      return;

    gtk_gesture_drag_get_start_point (GTK_GESTURE_DRAG (gesture), &x, &y);

    if (ABS (dy) >= ABS (dx) ||
        g_get_monotonic_time () - self->start_time > REST_TIME ||
        !ephy_tab_swipe_begin (self, x, y)) {
      gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_DENIED);
      return;
    }

    gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_CLAIMED);
  }

  ephy_tab_swipe_move_to (self, dx);
}

static void
drag_end_cb (EphyTabSwipe *self,
             double        dx,
             double        dy,
             GtkGesture   *gesture)
{
  gint64 duration = g_get_monotonic_time () - self->start_time;

  if (gtk_gesture_get_sequence_state (gesture, gtk_gesture_get_last_updated_sequence (gesture)) != GTK_EVENT_SEQUENCE_CLAIMED)
    return;

  ephy_tab_swipe_end (self,
                      ABS (dx) > graphene_rect_get_width (&self->bounds) * CLOSE_DISTANCE ||
                      (ABS (dx) > FLICK_DISTANCE && duration < FLICK_TIME));
}

static void
drag_cancel_cb (EphyTabSwipe *self)
{
  if (self->picture && adw_animation_get_state (self->animation) != ADW_ANIMATION_PLAYING)
    ephy_tab_swipe_end (self, FALSE);
}

static void
ephy_tab_swipe_snapshot (GtkWidget   *widget,
                         GtkSnapshot *snapshot)
{
  EphyTabSwipe *self = EPHY_TAB_SWIPE (widget);
  double width = graphene_rect_get_width (&self->bounds);

  gtk_widget_snapshot_child (widget, GTK_WIDGET (self->overview), snapshot);

  if (!self->picture || width <= 0)
    return;

  gtk_snapshot_push_opacity (snapshot, CLAMP (1 - ABS (self->offset) / (width * 1.5), 0, 1));
  gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (self->bounds.origin.x + self->offset,
                                                          self->bounds.origin.y));
  gdk_paintable_snapshot (self->picture, snapshot, width, graphene_rect_get_height (&self->bounds));
  gtk_snapshot_pop (snapshot);
}

static void
ephy_tab_swipe_dispose (GObject *object)
{
  EphyTabSwipe *self = EPHY_TAB_SWIPE (object);

  if (self->animation)
    adw_animation_pause (self->animation);
  g_clear_object (&self->animation);
  if (self->overview_animation)
    adw_animation_pause (self->overview_animation);
  g_clear_object (&self->overview_animation);
  g_clear_handle_id (&self->deferred_id, g_source_remove);
  g_clear_pointer (&self->deferred_pages, g_ptr_array_unref);
  g_clear_weak_pointer (&self->thumbnail);
  g_clear_weak_pointer (&self->page);
  g_clear_object (&self->picture);

  if (self->overview)
    gtk_widget_unparent (GTK_WIDGET (self->overview));
  self->overview = NULL;

  G_OBJECT_CLASS (ephy_tab_swipe_parent_class)->dispose (object);
}

static void
ephy_tab_swipe_class_init (EphyTabSwipeClass *klass)
{
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  G_OBJECT_CLASS (klass)->dispose = ephy_tab_swipe_dispose;
  widget_class->snapshot = ephy_tab_swipe_snapshot;

  gtk_widget_class_set_layout_manager_type (widget_class, GTK_TYPE_BIN_LAYOUT);
}

static void
ephy_tab_swipe_init (EphyTabSwipe *self)
{
  GtkGesture *gesture;

  self->animation = adw_timed_animation_new (GTK_WIDGET (self), 0, 0, ANIMATION_DURATION,
                                             adw_callback_animation_target_new ((AdwAnimationTargetFunc)set_offset,
                                                                                self, NULL));
  g_signal_connect_object (self->animation, "done",
                           G_CALLBACK (animation_done_cb), self, G_CONNECT_SWAPPED);

  gesture = gtk_gesture_drag_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (gesture), TRUE);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (gesture), GTK_PHASE_CAPTURE);
  g_signal_connect_object (gesture, "drag-begin", G_CALLBACK (drag_begin_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (gesture, "drag-update", G_CALLBACK (drag_update_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (gesture, "drag-end", G_CALLBACK (drag_end_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (gesture, "cancel", G_CALLBACK (drag_cancel_cb), self, G_CONNECT_SWAPPED);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (gesture));
}

static void
ignore_value (double   value,
              gpointer user_data)
{
}

EphyTabSwipe *
ephy_tab_swipe_new (AdwTabOverview *overview)
{
  EphyTabSwipe *self = g_object_new (EPHY_TYPE_TAB_SWIPE, NULL);

  self->overview = overview;
  gtk_widget_set_parent (GTK_WIDGET (overview), GTK_WIDGET (self));

  /* On the same widget, so that it ends at once in the same cases */
  self->overview_animation = adw_timed_animation_new (GTK_WIDGET (overview), 0, 1, OVERVIEW_DURATION,
                                                      adw_callback_animation_target_new (ignore_value, NULL, NULL));
  self->deferred_pages = g_ptr_array_new_with_free_func (g_object_unref);
  g_signal_connect_object (self->overview_animation, "done",
                           G_CALLBACK (overview_animation_done_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (overview, "notify::open",
                           G_CALLBACK (overview_open_changed_cb), self, G_CONNECT_SWAPPED);

  return self;
}

void
ephy_tab_swipe_set_enabled (EphyTabSwipe *self,
                            gboolean      enabled)
{
  self->enabled = enabled;
}

static gboolean
is_overview_moving (EphyTabSwipe *self)
{
  return self->deferred_id ||
         (self->overview_animation && adw_animation_get_state (self->overview_animation) == ADW_ANIMATION_PLAYING);
}

/**
 * ephy_tab_swipe_defer_close:
 * @self: an #EphyTabSwipe
 * @page: a page that is asked to close
 *
 * For #AdwTabView::close-page. If the overview is opening or closing, the page
 * is asked again as soon as that is done.
 *
 * Returns: whether to leave the page alone for now
 */
gboolean
ephy_tab_swipe_defer_close (EphyTabSwipe *self,
                            AdwTabPage   *page)
{
  if (!is_overview_moving (self))
    return FALSE;

  g_ptr_array_add (self->deferred_pages, g_object_ref (page));

  return TRUE;
}

/**
 * ephy_tab_swipe_begin:
 * @self: an #EphyTabSwipe
 * @x: where the finger is
 * @y: where the finger is
 *
 * Returns: whether there is a tab that can be closed
 */
gboolean
ephy_tab_swipe_begin (EphyTabSwipe *self,
                      double        x,
                      double        y)
{
  GtkWidget *thumbnail;
  g_autoptr (AdwTabPage) page = NULL;
  g_autoptr (GdkPaintable) paintable = NULL;

  /* The tab would only come back until it can be closed */
  if (is_overview_moving (self))
    return FALSE;

  /* Finish the swipe before, it may close a tab */
  if (adw_animation_get_state (self->animation) == ADW_ANIMATION_PLAYING)
    adw_animation_skip (self->animation);

  thumbnail = find_thumbnail (self, x, y);
  if (!thumbnail)
    return FALSE;

  g_object_get (thumbnail, "page", &page, NULL);
  if (!page || adw_tab_page_get_pinned (page) ||
      !gtk_widget_compute_bounds (thumbnail, GTK_WIDGET (self), &self->bounds))
    return FALSE;

  /* A picture of it can leave the place in the grid, the thumbnail cannot */
  paintable = gtk_widget_paintable_new (thumbnail);
  self->picture = gdk_paintable_get_current_image (paintable);
  g_set_weak_pointer (&self->thumbnail, thumbnail);
  g_set_weak_pointer (&self->page, page);
  gtk_widget_set_opacity (thumbnail, 0);

  return TRUE;
}

void
ephy_tab_swipe_move_to (EphyTabSwipe *self,
                        double        offset)
{
  if (self->picture)
    set_offset (offset, self);
}

void
ephy_tab_swipe_end (EphyTabSwipe *self,
                    gboolean      close_tab)
{
  double width = graphene_rect_get_width (&self->bounds) * 1.5;

  if (!self->picture)
    return;

  self->close_tab = close_tab;
  adw_timed_animation_set_value_from (ADW_TIMED_ANIMATION (self->animation), self->offset);
  adw_timed_animation_set_value_to (ADW_TIMED_ANIMATION (self->animation),
                                    !close_tab ? 0 : self->offset < 0 ? -width : width);
  adw_animation_play (self->animation);
}
