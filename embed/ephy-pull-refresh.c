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
#include "ephy-pull-refresh.h"

#include <priel.h>

/**
 * EphyPullRefresh:
 *
 * Reloads a page that is pulled down at its top.
 *
 * Only the page knows whether it is at its top and whether a drag is its own,
 * and it answers from another process. So pull_refresh.js reports twice: where
 * the page is, before any touch, and for each touch whether it may pull. The
 * first lets the gesture begin, the second can still stop it, and without a
 * "yes" for this very touch nothing is reloaded.
 */

/* The question about a form that was filled in may stop the reload */
#define RELOAD_START_TIME 1000

struct _EphyPullRefresh {
  AdwBin parent_instance;

  EphyWebView *web_view; /* unowned, inside the child */
  PrielRefreshView *refresh_view;

  gboolean active;
  gboolean at_top;
  gboolean allowed;
  guint reload_start_id;
};

G_DEFINE_FINAL_TYPE (EphyPullRefresh, ephy_pull_refresh, ADW_TYPE_BIN)

static void
finish (EphyPullRefresh *self)
{
  g_clear_handle_id (&self->reload_start_id, g_source_remove);
  priel_refresh_view_set_refreshing (self->refresh_view, FALSE);
}

static void
reload_start_cb (gpointer user_data)
{
  EphyPullRefresh *self = user_data;

  self->reload_start_id = 0;

  if (!ephy_web_view_is_loading (self->web_view))
    finish (self);
}

static void
refresh_requested_cb (EphyPullRefresh *self)
{
  if (!self->allowed || !gtk_widget_activate_action (GTK_WIDGET (self), "toolbar.reload", NULL)) {
    finish (self);
    return;
  }

  g_clear_handle_id (&self->reload_start_id, g_source_remove);
  self->reload_start_id = g_timeout_add_once (RELOAD_START_TIME, reload_start_cb, self);
}

static void
load_changed_cb (EphyPullRefresh *self,
                 WebKitLoadEvent  load_event)
{
  /* The new page reports for itself */
  if (load_event == WEBKIT_LOAD_COMMITTED)
    self->at_top = FALSE;

  if (load_event == WEBKIT_LOAD_COMMITTED || load_event == WEBKIT_LOAD_FINISHED)
    finish (self);
}

static void
web_process_terminated_cb (EphyPullRefresh *self)
{
  self->at_top = FALSE;
  finish (self);
}

static void
message_received_cb (EphyPullRefresh *self,
                     JSCValue        *message)
{
  g_autoptr (JSCValue) page_id = NULL;
  g_autoptr (JSCValue) report = NULL;
  g_autofree char *text = NULL;

  /* Pages that belong together share the content manager */
  page_id = jsc_value_object_get_property (message, "pageID");
  if (jsc_value_to_double (page_id) != webkit_web_view_get_page_id (WEBKIT_WEB_VIEW (self->web_view)))
    return;

  report = jsc_value_object_get_property (message, "report");
  text = jsc_value_to_string (report);
  ephy_pull_refresh_handle_report (self, text);
}

static gboolean
event_cb (EphyPullRefresh *self,
          GdkEvent        *event)
{
  switch ((int)gdk_event_get_event_type (event)) {
    case GDK_TOUCH_BEGIN:
      ephy_pull_refresh_begin_touch (self, gdk_touch_event_get_emulating_pointer (event));
      break;
    case GDK_SCROLL:
      /* A wheel says nothing before it moves, so there is no answer to wait for */
      priel_refresh_view_set_enabled (self->refresh_view, FALSE);
      break;
    default:
      break;
  }

  return GDK_EVENT_PROPAGATE;
}

static void
measure_page (GtkWidget      *widget,
              GtkOrientation  orientation,
              int             for_size,
              int            *minimum,
              int            *natural,
              int            *minimum_baseline,
              int            *natural_baseline)
{
  gtk_widget_measure (adw_bin_get_child (ADW_BIN (widget)), orientation, for_size,
                      minimum, natural, minimum_baseline, natural_baseline);
}

/* The page moves down and keeps its size: otherwise it would be laid out again
 * for every step of the finger */
static void
allocate_page (GtkWidget *widget,
               int        width,
               int        height,
               int        baseline)
{
  GtkWidget *view = gtk_widget_get_parent (widget);

  gtk_widget_allocate (adw_bin_get_child (ADW_BIN (widget)), width,
                       MAX (height, gtk_widget_get_height (view)), baseline, NULL);
}

static void
ephy_pull_refresh_dispose (GObject *object)
{
  EphyPullRefresh *self = EPHY_PULL_REFRESH (object);

  g_clear_handle_id (&self->reload_start_id, g_source_remove);

  G_OBJECT_CLASS (ephy_pull_refresh_parent_class)->dispose (object);
}

static void
ephy_pull_refresh_class_init (EphyPullRefreshClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = ephy_pull_refresh_dispose;
}

static void
ephy_pull_refresh_init (EphyPullRefresh *self)
{
  GtkEventController *controller;

  self->refresh_view = PRIEL_REFRESH_VIEW (priel_refresh_view_new ());
  priel_refresh_view_set_enabled (self->refresh_view, FALSE);
  g_signal_connect_object (self->refresh_view, "refresh-requested",
                           G_CALLBACK (refresh_requested_cb), self, G_CONNECT_SWAPPED);
  adw_bin_set_child (ADW_BIN (self), GTK_WIDGET (self->refresh_view));
  gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);

  /* Before the gesture of the refresh view, which decides when the touch begins */
  controller = gtk_event_controller_legacy_new ();
  gtk_event_controller_set_propagation_phase (controller, GTK_PHASE_CAPTURE);
  g_signal_connect_swapped (controller, "event", G_CALLBACK (event_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), controller);
}

/**
 * ephy_pull_refresh_new:
 * @web_view: the #EphyWebView that is reloaded
 * @child: the widget to pull, @web_view or what it is in
 */
GtkWidget *
ephy_pull_refresh_new (EphyWebView *web_view,
                       GtkWidget   *child)
{
  EphyPullRefresh *self = g_object_new (EPHY_TYPE_PULL_REFRESH, NULL);
  GtkWidget *page = adw_bin_new ();

  self->web_view = web_view;

  gtk_widget_set_layout_manager (page, gtk_custom_layout_new (NULL, measure_page, allocate_page));
  adw_bin_set_child (ADW_BIN (page), child);
  priel_refresh_view_set_child (self->refresh_view, page);

  g_signal_connect_object (web_view, "load-changed",
                           G_CALLBACK (load_changed_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (web_view, "web-process-terminated",
                           G_CALLBACK (web_process_terminated_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (webkit_web_view_get_user_content_manager (WEBKIT_WEB_VIEW (web_view)),
                           "script-message-received::pullRefresh",
                           G_CALLBACK (message_received_cb), self, G_CONNECT_SWAPPED);

  return GTK_WIDGET (self);
}

EphyWebView *
ephy_pull_refresh_get_web_view (EphyPullRefresh *self)
{
  g_assert (EPHY_IS_PULL_REFRESH (self));

  return self->web_view;
}

/**
 * ephy_pull_refresh_set_active:
 * @self: an #EphyPullRefresh
 * @active: whether the page can be pulled at all
 */
void
ephy_pull_refresh_set_active (EphyPullRefresh *self,
                              gboolean         active)
{
  g_assert (EPHY_IS_PULL_REFRESH (self));

  self->active = active;
  if (!active)
    priel_refresh_view_set_enabled (self->refresh_view, FALSE);
}

/**
 * ephy_pull_refresh_handle_report:
 * @self: an #EphyPullRefresh
 * @report: "top" or "scrolled" for the page, "yes" or "no" for the touch
 */
void
ephy_pull_refresh_handle_report (EphyPullRefresh *self,
                                 const char      *report)
{
  g_assert (EPHY_IS_PULL_REFRESH (self));

  if (strcmp (report, "top") == 0) {
    self->at_top = TRUE;
  } else if (strcmp (report, "scrolled") == 0) {
    self->at_top = FALSE;
  } else if (strcmp (report, "yes") == 0) {
    self->allowed = TRUE;
  } else {
    self->allowed = FALSE;
    priel_refresh_view_set_enabled (self->refresh_view, FALSE);
  }
}

/**
 * ephy_pull_refresh_begin_touch:
 * @self: an #EphyPullRefresh
 * @is_first: whether no other finger is on the page
 *
 * Returns: whether this touch can become a pull
 */
gboolean
ephy_pull_refresh_begin_touch (EphyPullRefresh *self,
                               gboolean         is_first)
{
  gboolean enabled;

  g_assert (EPHY_IS_PULL_REFRESH (self));

  self->allowed = FALSE;
  enabled = is_first && self->active && self->at_top && !ephy_web_view_is_overview (self->web_view);
  priel_refresh_view_set_enabled (self->refresh_view, enabled);

  return enabled;
}
