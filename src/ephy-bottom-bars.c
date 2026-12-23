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

#include "ephy-reader-handler.h"
#include "ephy-uri-helpers.h"

#include <glib/gi18n.h>

/**
 * EphyBottomBars:
 *
 * The address bar and the buttons at the bottom of a narrow window.
 *
 * The bars follow the finger out of the window while the page scrolls down, and
 * come back when it scrolls up. A thin line with the host stays, so that the page
 * cannot hide where it comes from. The page above gets its new height once, when
 * the bars start to move away or have come back: to lay out a page for every
 * frame of a movement is too slow on a phone.
 *
 * The address bar can be moved sideways to go to the tab next to this one.
 */

#define ANIMATION_DURATION 200
#define DRAG_THRESHOLD 12
/* Not more than GTK's: beyond that the header bar moves the window */
#define SWIPE_THRESHOLD 8
#define SWIPE_DISTANCE 0.35
#define SWIPE_FLICK_DISTANCE 40
#define SWIPE_FLICK_TIME (300 * 1000)

struct _EphyBottomBars {
  GtkWidget parent_instance;

  GtkWidget *collapsed_button;
  GtkWidget *background;
  GtkWidget *header_bin;
  GtkWidget *neighbor_bin;
  GtkWidget *neighbor_label;
  GtkWidget *action_bar_bin;

  AdwTabView *tab_view;

  /* 0: the bars are there, 1: only the line with the host is */
  double hidden;
  double last_dy;
  gboolean can_hide;
  gboolean typing;
  AdwAnimation *hide_animation;

  double swipe_offset;
  AdwTabPage *swipe_page;
  gboolean swipe_commit;
  AdwAnimation *swipe_animation;

  gboolean scrolling;
  GdkEventSequence *touch_sequence;
  double touch_x;
  double touch_y;

  gboolean swiping;
  gint64 swipe_start_time;
};

enum {
  SCROLL_BEGIN,
  LAST_SIGNAL
};

static guint signals[LAST_SIGNAL];

G_DEFINE_FINAL_TYPE (EphyBottomBars, ephy_bottom_bars, GTK_TYPE_WIDGET)

static int
measure_height (GtkWidget *widget,
                int        width)
{
  int natural;

  if (!gtk_widget_should_layout (widget))
    return 0;

  gtk_widget_measure (widget, GTK_ORIENTATION_VERTICAL, width, NULL, &natural, NULL, NULL);

  return natural;
}

/* Whoever types needs the room more than the buttons */
static int
get_action_bar_height (EphyBottomBars *self,
                       int             width)
{
  return self->typing ? 0 : measure_height (self->action_bar_bin, width);
}

static int
get_bars_height (EphyBottomBars *self,
                 int             width)
{
  return measure_height (self->header_bin, width) + get_action_bar_height (self, width);
}

static void
ephy_bottom_bars_measure (GtkWidget      *widget,
                          GtkOrientation  orientation,
                          int             for_size,
                          int            *minimum,
                          int            *natural,
                          int            *minimum_baseline,
                          int            *natural_baseline)
{
  EphyBottomBars *self = EPHY_BOTTOM_BARS (widget);
  int height;

  if (orientation == GTK_ORIENTATION_HORIZONTAL) {
    GtkWidget *children[] = { self->header_bin, self->action_bar_bin };

    *minimum = *natural = 0;

    for (guint i = 0; i < G_N_ELEMENTS (children); i++) {
      int child_minimum, child_natural;

      gtk_widget_measure (children[i], orientation, -1, &child_minimum, &child_natural, NULL, NULL);
      *minimum = MAX (*minimum, child_minimum);
      *natural = MAX (*natural, child_natural);
    }

    return;
  }

  height = get_bars_height (self, for_size);
  if (height > 0 && self->hidden > 0)
    height = measure_height (self->collapsed_button, for_size);

  *minimum = *natural = height;
}

static void
allocate_child (GtkWidget *child,
                double     x,
                double     y,
                int        width,
                int        height)
{
  graphene_point_t point = GRAPHENE_POINT_INIT (x, y);

  if (gtk_widget_should_layout (child))
    gtk_widget_allocate (child, width, height, -1, gsk_transform_translate (NULL, &point));
}

static void
ephy_bottom_bars_size_allocate (GtkWidget *widget,
                                int        width,
                                int        height,
                                int        baseline)
{
  EphyBottomBars *self = EPHY_BOTTOM_BARS (widget);
  int header_height = measure_height (self->header_bin, width);
  int action_bar_height = get_action_bar_height (self, width);
  int bars_height = header_height + action_bar_height;
  gboolean show_bars = self->hidden < 1;
  double y = self->hidden > 0 ? height - round ((1 - self->hidden) * bars_height) : 0;

  gtk_widget_set_child_visible (self->collapsed_button, self->hidden > 0 && bars_height > 0);
  gtk_widget_set_child_visible (self->background, show_bars && bars_height > 0);
  gtk_widget_set_child_visible (self->header_bin, show_bars);
  gtk_widget_set_child_visible (self->action_bar_bin, show_bars && !self->typing);
  gtk_widget_set_child_visible (self->neighbor_bin, show_bars && self->swipe_page && self->swipe_offset != 0);

  allocate_child (self->collapsed_button, 0, 0, width, MAX (height, measure_height (self->collapsed_button, width)));
  allocate_child (self->background, 0, y, width, bars_height);
  allocate_child (self->header_bin, self->swipe_offset, y, width, header_height);
  allocate_child (self->neighbor_bin,
                  self->swipe_offset + (self->swipe_offset > 0 ? -width : width), y,
                  width, header_height);
  if (!self->typing)
    allocate_child (self->action_bar_bin, 0, y + header_height, width, action_bar_height);
}

static void
set_hidden (double          hidden,
            EphyBottomBars *self)
{
  gboolean resize;

  hidden = CLAMP (hidden, 0, 1);
  if (hidden == self->hidden)
    return;

  resize = (hidden > 0) != (self->hidden > 0);
  self->hidden = hidden;

  if (resize)
    gtk_widget_queue_resize (GTK_WIDGET (self));
  else
    gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
set_swipe_offset (double          offset,
                  EphyBottomBars *self)
{
  self->swipe_offset = offset;
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
animate_hidden (EphyBottomBars *self,
                double          hidden)
{
  adw_animation_pause (self->hide_animation);

  if (self->hidden == hidden)
    return;

  adw_timed_animation_set_value_from (ADW_TIMED_ANIMATION (self->hide_animation), self->hidden);
  adw_timed_animation_set_value_to (ADW_TIMED_ANIMATION (self->hide_animation), hidden);
  adw_animation_play (self->hide_animation);
}

/* This line is there to tell which site the page is from, so it must not show
 * anything the page can choose freely, like the end of a long address. */
static char *
get_short_address (const char *address)
{
  g_autofree char *host = NULL;
  g_autofree char *scheme = NULL;

  if (!address)
    return g_strdup ("");

  if (g_str_has_prefix (address, EPHY_READER_SCHEME ":"))
    address += strlen (EPHY_READER_SCHEME ":");

  host = ephy_uri_get_decoded_host (address);
  if (host && *host)
    return g_steal_pointer (&host);

  scheme = g_uri_parse_scheme (address);

  return scheme ? g_strconcat (scheme, ":", NULL) : g_strdup ("");
}

static void
set_swipe_page (EphyBottomBars *self,
                AdwTabPage     *page)
{
  if (page == self->swipe_page)
    return;

  g_set_weak_pointer (&self->swipe_page, page);

  if (page)
    gtk_label_set_label (GTK_LABEL (self->neighbor_label), adw_tab_page_get_title (page));
}

static AdwTabPage *
get_neighbor (EphyBottomBars *self,
              double          offset)
{
  AdwTabPage *page;
  int position;

  if (!self->tab_view || offset == 0)
    return NULL;

  page = adw_tab_view_get_selected_page (self->tab_view);
  if (!page)
    return NULL;

  position = adw_tab_view_get_page_position (self->tab_view, page);

  if ((offset < 0) == (gtk_widget_get_direction (GTK_WIDGET (self)) != GTK_TEXT_DIR_RTL))
    position++;
  else
    position--;

  if (position < 0 || position >= adw_tab_view_get_n_pages (self->tab_view))
    return NULL;

  return adw_tab_view_get_nth_page (self->tab_view, position);
}

static void
swipe_done_cb (EphyBottomBars *self)
{
  AdwTabPage *page = self->swipe_commit ? self->swipe_page : NULL;

  self->swipe_commit = FALSE;

  /* The page can have moved to another window during the animation */
  if (page && adw_tab_view_get_page (self->tab_view, adw_tab_page_get_child (page)) == page)
    adw_tab_view_set_selected_page (self->tab_view, page);

  set_swipe_page (self, NULL);
  set_swipe_offset (0, self);
}

/* Finish a movement that is still going on, before the next one starts */
static void
swipe_finish (EphyBottomBars *self)
{
  if (adw_animation_get_state (self->swipe_animation) == ADW_ANIMATION_PLAYING)
    adw_animation_skip (self->swipe_animation);
}

static gboolean
is_editing (EphyBottomBars *self)
{
  GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (self));
  GtkWidget *focus = root ? gtk_root_get_focus (root) : NULL;

  return GTK_IS_EDITABLE (focus) && gtk_widget_is_ancestor (focus, self->header_bin);
}

static void
swipe_begin_cb (EphyBottomBars *self,
                double          x,
                double          y,
                GtkGesture     *gesture)
{
  graphene_rect_t bounds;

  self->swiping = FALSE;

  if (self->hidden > 0 || !self->tab_view || is_editing (self) ||
      !gtk_widget_compute_bounds (self->header_bin, GTK_WIDGET (self), &bounds) ||
      !graphene_rect_contains_point (&bounds, &GRAPHENE_POINT_INIT (x, y))) {
    gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_DENIED);
    return;
  }

  swipe_finish (self);
  self->swipe_start_time = g_get_monotonic_time ();
}

static void
swipe_update_cb (EphyBottomBars *self,
                 double          dx,
                 double          dy,
                 GtkGesture     *gesture)
{
  if (!self->swiping) {
    if (ABS (dy) > SWIPE_THRESHOLD && ABS (dy) >= ABS (dx)) {
      gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_DENIED);
      return;
    }

    if (ABS (dx) < SWIPE_THRESHOLD)
      return;

    self->swiping = TRUE;
    gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_CLAIMED);
  }

  ephy_bottom_bars_swipe_to (self, dx);
}

static void
swipe_end_cb (EphyBottomBars *self,
              double          dx,
              double          dy,
              GtkGesture     *gesture)
{
  gint64 duration = g_get_monotonic_time () - self->swipe_start_time;
  int width = gtk_widget_get_width (GTK_WIDGET (self));

  if (!self->swiping)
    return;

  self->swiping = FALSE;
  ephy_bottom_bars_swipe_end (self,
                              ABS (dx) > width * SWIPE_DISTANCE ||
                              (ABS (dx) > SWIPE_FLICK_DISTANCE && duration < SWIPE_FLICK_TIME));
}

static void
swipe_cancel_cb (EphyBottomBars *self)
{
  if (!self->swiping)
    return;

  self->swiping = FALSE;
  ephy_bottom_bars_swipe_end (self, FALSE);
}

static void
page_touch_end (EphyBottomBars *self)
{
  self->touch_sequence = NULL;

  if (!self->scrolling)
    return;

  self->scrolling = FALSE;
  ephy_bottom_bars_scroll_end (self);
}

/* Not a gesture: the web view claims the touch as soon as it scrolls, and that
 * cancels every gesture around it. */
static gboolean
page_event_cb (EphyBottomBars *self,
               GdkEvent       *event)
{
  GdkEventSequence *sequence = gdk_event_get_event_sequence (event);
  double x, y;

  switch (gdk_event_get_event_type (event)) {
    case GDK_TOUCH_BEGIN:
      /* A second finger zooms */
      if (self->touch_sequence) {
        page_touch_end (self);
        break;
      }

      if (!gtk_widget_get_mapped (GTK_WIDGET (self)))
        break;

      self->touch_sequence = sequence;
      gdk_event_get_position (event, &self->touch_x, &self->touch_y);
      if (self->hidden == 0)
        g_signal_emit (self, signals[SCROLL_BEGIN], 0);
      break;

    case GDK_TOUCH_UPDATE:
      if (!self->touch_sequence || sequence != self->touch_sequence)
        break;

      gdk_event_get_position (event, &x, &y);

      if (!self->scrolling) {
        if (ABS (y - self->touch_y) < DRAG_THRESHOLD || ABS (y - self->touch_y) < ABS (x - self->touch_x))
          break;

        self->scrolling = TRUE;
      } else {
        ephy_bottom_bars_scroll_by (self, self->touch_y - y);
      }

      self->touch_y = y;
      break;

    case GDK_TOUCH_END:
    case GDK_TOUCH_CANCEL:
      if (sequence == self->touch_sequence)
        page_touch_end (self);
      break;

    default:
      break;
  }

  return GDK_EVENT_PROPAGATE;
}

static gboolean
page_scroll_cb (EphyBottomBars *self,
                double          dx,
                double          dy)
{
  if (!gtk_widget_get_mapped (GTK_WIDGET (self)) || dy == 0 || self->scrolling)
    return GDK_EVENT_PROPAGATE;

  if (self->hidden == 0)
    g_signal_emit (self, signals[SCROLL_BEGIN], 0);

  if (dy < 0 || self->can_hide)
    animate_hidden (self, dy > 0 ? 1 : 0);

  return GDK_EVENT_PROPAGATE;
}

static void
ephy_bottom_bars_dispose (GObject *object)
{
  EphyBottomBars *self = EPHY_BOTTOM_BARS (object);

  if (self->hide_animation)
    adw_animation_pause (self->hide_animation);
  if (self->swipe_animation)
    adw_animation_pause (self->swipe_animation);
  g_clear_object (&self->hide_animation);
  g_clear_object (&self->swipe_animation);

  g_clear_weak_pointer (&self->swipe_page);
  g_clear_weak_pointer (&self->tab_view);

  g_clear_pointer (&self->collapsed_button, gtk_widget_unparent);
  g_clear_pointer (&self->background, gtk_widget_unparent);
  g_clear_pointer (&self->header_bin, gtk_widget_unparent);
  g_clear_pointer (&self->neighbor_bin, gtk_widget_unparent);
  g_clear_pointer (&self->action_bar_bin, gtk_widget_unparent);

  G_OBJECT_CLASS (ephy_bottom_bars_parent_class)->dispose (object);
}

static void
ephy_bottom_bars_class_init (EphyBottomBarsClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = ephy_bottom_bars_dispose;

  widget_class->measure = ephy_bottom_bars_measure;
  widget_class->size_allocate = ephy_bottom_bars_size_allocate;

  /**
   * EphyBottomBars::scroll-begin:
   *
   * The page may begin to scroll while the bars are there. A handler can call
   * ephy_bottom_bars_set_can_hide(), now or a little later.
   */
  signals[SCROLL_BEGIN] = g_signal_new ("scroll-begin",
                                        G_TYPE_FROM_CLASS (klass),
                                        G_SIGNAL_RUN_LAST,
                                        0, NULL, NULL, NULL,
                                        G_TYPE_NONE, 0);

  gtk_widget_class_set_css_name (widget_class, "bottombars");
}

static void
ephy_bottom_bars_init (EphyBottomBars *self)
{
  GtkGesture *gesture;
  GtkWidget *label;
  GtkWidget *widget = GTK_WIDGET (self);

  self->can_hide = TRUE;

  /* From the bottom to the top */
  self->collapsed_button = gtk_button_new ();
  label = gtk_label_new (NULL);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_START);
  gtk_button_set_child (GTK_BUTTON (self->collapsed_button), label);
  gtk_widget_set_tooltip_text (self->collapsed_button, _("Show Toolbars"));
  gtk_widget_add_css_class (self->collapsed_button, "collapsed");
  gtk_widget_set_parent (self->collapsed_button, widget);
  g_signal_connect_object (self->collapsed_button, "clicked",
                           G_CALLBACK (ephy_bottom_bars_reveal), self, G_CONNECT_SWAPPED);

  self->background = adw_bin_new ();
  gtk_widget_add_css_class (self->background, "background-bar");
  gtk_widget_set_parent (self->background, widget);

  self->neighbor_label = gtk_label_new (NULL);
  gtk_label_set_ellipsize (GTK_LABEL (self->neighbor_label), PANGO_ELLIPSIZE_END);
  gtk_widget_add_css_class (self->neighbor_label, "neighbor");
  self->neighbor_bin = adw_bin_new ();
  adw_bin_set_child (ADW_BIN (self->neighbor_bin), self->neighbor_label);
  gtk_widget_set_can_target (self->neighbor_bin, FALSE);
  gtk_widget_set_parent (self->neighbor_bin, widget);

  self->header_bin = adw_bin_new ();
  gtk_widget_set_parent (self->header_bin, widget);

  self->action_bar_bin = adw_bin_new ();
  gtk_widget_set_parent (self->action_bar_bin, widget);

  self->hide_animation = adw_timed_animation_new (widget, 0, 0, ANIMATION_DURATION,
                                                  adw_callback_animation_target_new ((AdwAnimationTargetFunc)set_hidden,
                                                                                     self, NULL));
  self->swipe_animation = adw_timed_animation_new (widget, 0, 0, ANIMATION_DURATION,
                                                   adw_callback_animation_target_new ((AdwAnimationTargetFunc)set_swipe_offset,
                                                                                      self, NULL));
  g_signal_connect_object (self->swipe_animation, "done",
                           G_CALLBACK (swipe_done_cb), self, G_CONNECT_SWAPPED);

  gesture = gtk_gesture_drag_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (gesture), TRUE);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (gesture), GTK_PHASE_CAPTURE);
  g_signal_connect_object (gesture, "drag-begin", G_CALLBACK (swipe_begin_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (gesture, "drag-update", G_CALLBACK (swipe_update_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (gesture, "drag-end", G_CALLBACK (swipe_end_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (gesture, "cancel", G_CALLBACK (swipe_cancel_cb), self, G_CONNECT_SWAPPED);
  gtk_widget_add_controller (widget, GTK_EVENT_CONTROLLER (gesture));
}

EphyBottomBars *
ephy_bottom_bars_new (void)
{
  return g_object_new (EPHY_TYPE_BOTTOM_BARS, NULL);
}

void
ephy_bottom_bars_set_header (EphyBottomBars *self,
                             GtkWidget      *header)
{
  adw_bin_set_child (ADW_BIN (self->header_bin), header);
}

void
ephy_bottom_bars_set_action_bar (EphyBottomBars *self,
                                 GtkWidget      *action_bar)
{
  adw_bin_set_child (ADW_BIN (self->action_bar_bin), action_bar);
}

void
ephy_bottom_bars_set_tab_view (EphyBottomBars *self,
                               AdwTabView     *tab_view)
{
  GtkEventController *controller;

  g_assert (!self->tab_view);
  g_set_weak_pointer (&self->tab_view, tab_view);

  g_signal_connect_object (tab_view, "notify::selected-page",
                           G_CALLBACK (ephy_bottom_bars_reveal), self, G_CONNECT_SWAPPED);

  controller = gtk_event_controller_legacy_new ();
  gtk_event_controller_set_propagation_phase (controller, GTK_PHASE_CAPTURE);
  g_signal_connect_object (controller, "event", G_CALLBACK (page_event_cb), self, G_CONNECT_SWAPPED);
  gtk_widget_add_controller (GTK_WIDGET (tab_view), controller);

  controller = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
  gtk_event_controller_set_propagation_phase (controller, GTK_PHASE_CAPTURE);
  g_signal_connect_object (controller, "scroll", G_CALLBACK (page_scroll_cb), self, G_CONNECT_SWAPPED);
  gtk_widget_add_controller (GTK_WIDGET (tab_view), controller);
}

void
ephy_bottom_bars_set_address (EphyBottomBars *self,
                              const char     *address)
{
  g_autofree char *text = get_short_address (address);

  gtk_label_set_label (GTK_LABEL (gtk_button_get_child (GTK_BUTTON (self->collapsed_button))), text);
}

void
ephy_bottom_bars_reveal (EphyBottomBars *self)
{
  /* A layout before the first step of the animation would hide the bars again,
   * and the address would lose the focus that Ctrl+L has just given it */
  if (self->hidden == 1)
    set_hidden (0.99, self);

  animate_hidden (self, 0);
}

/**
 * ephy_bottom_bars_set_can_hide:
 * @self: an #EphyBottomBars
 * @can_hide: whether the page is long enough to scroll
 *
 * Nothing is gained when the bars of a page that fits go away.
 */
void
ephy_bottom_bars_set_can_hide (EphyBottomBars *self,
                               gboolean        can_hide)
{
  self->can_hide = can_hide;

  if (!can_hide && !self->typing)
    ephy_bottom_bars_reveal (self);
}

/**
 * ephy_bottom_bars_set_typing:
 * @self: an #EphyBottomBars
 * @typing: whether an on-screen keyboard is open
 * @show_address: whether the address stays, because it is what is typed
 *
 * Makes room above the keyboard: the buttons go away, and the address too when
 * it is not in use. The line with the host stays and brings the address back.
 */
void
ephy_bottom_bars_set_typing (EphyBottomBars *self,
                             gboolean        typing,
                             gboolean        show_address)
{
  if (typing != self->typing) {
    self->typing = typing;
    gtk_widget_queue_resize (GTK_WIDGET (self));
  }

  if (typing && !show_address)
    animate_hidden (self, 1);
  else
    ephy_bottom_bars_reveal (self);
}

gboolean
ephy_bottom_bars_get_revealed (EphyBottomBars *self)
{
  return self->hidden == 0;
}

void
ephy_bottom_bars_scroll_by (EphyBottomBars *self,
                            double          dy)
{
  int height = get_bars_height (self, gtk_widget_get_width (GTK_WIDGET (self)));

  if (dy == 0 || height == 0 || (dy > 0 && !self->can_hide && !self->typing))
    return;

  adw_animation_pause (self->hide_animation);
  self->last_dy = dy;
  set_hidden (self->hidden + dy / height, self);
}

void
ephy_bottom_bars_scroll_end (EphyBottomBars *self)
{
  if (self->hidden > 0 && self->hidden < 1)
    animate_hidden (self, self->last_dy > 0 ? 1 : 0);
}

void
ephy_bottom_bars_swipe_to (EphyBottomBars *self,
                           double          offset)
{
  AdwTabPage *page = get_neighbor (self, offset);

  set_swipe_page (self, page);

  /* There is no tab on this side: show it by moving less than the finger */
  if (!page)
    offset /= 4;

  set_swipe_offset (offset, self);
}

void
ephy_bottom_bars_swipe_end (EphyBottomBars *self,
                            gboolean        switch_tab)
{
  int width = gtk_widget_get_width (GTK_WIDGET (self));
  double to = 0;

  self->swipe_commit = switch_tab && self->swipe_page;
  if (self->swipe_commit)
    to = self->swipe_offset < 0 ? -width : width;

  adw_timed_animation_set_value_from (ADW_TIMED_ANIMATION (self->swipe_animation), self->swipe_offset);
  adw_timed_animation_set_value_to (ADW_TIMED_ANIMATION (self->swipe_animation), to);
  adw_animation_play (self->swipe_animation);
}
