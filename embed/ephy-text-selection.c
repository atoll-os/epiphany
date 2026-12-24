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
#include "ephy-text-selection.h"

#include "ephy-embed-shell.h"

#include <glib/gi18n.h>
#include <math.h>

/**
 * EphyTextSelection:
 *
 * Handles at the ends of a selection in a page, and a bar with what can be done
 * with it, as GTK has them for its own text. It lies over the page and takes
 * only what is on a handle.
 *
 * WebKitGTK lets a finger select a word, but not change what is selected.
 * text_selection.js says where the ends are and moves them. This side knows
 * whether the last input was a finger, and never what the text is, unless it is
 * searched for.
 */

/* As a widget of its own name, a handle looks like those of GTK. Around the drop
 * of 20 px there is room for a finger, which is part of the widget. */
#define HANDLE_CSS_NAME "cursor-handle"

/* The bar comes back when the page rests */
#define REST_TIME 250

typedef enum {
  START,
  END,
  N_ENDS
} End;

typedef struct {
  /* The character next to the end, in the coordinates of the page */
  graphene_rect_t line;
  gboolean visible;
  gboolean rtl;
} Edge;

struct _EphyTextSelection {
  GtkWidget parent_instance;

  EphyWebView *web_view; /* unowned, under this */
  GtkWidget *handles[N_ENDS];
  GtkWidget *bar;
  GtkWidget *cut_button;
  GtkWidget *copy_button;
  GtkWidget *paste_button;
  GtkWidget *search_button;
  GtkGesture *drag;
  GtkGesture *long_press;
  GCancellable *cancellable;

  Edge edges[N_ENDS];
  gboolean has_selection;
  gboolean by_touch;
  gboolean bar_wanted;
  guint bar_id;

  gboolean dragging;
  gboolean moved;
  End dragged;
  graphene_point_t finger;      /* where the finger is, if it were on the line */
  graphene_point_t grab_offset; /* from the finger to the line */

  /* Only one point is on its way to the page, so that a slow one does not get a queue */
  gboolean is_asking;
  gboolean has_next;
  GdkEventSequence *hold_sequence;
};

G_DEFINE_FINAL_TYPE (EphyTextSelection, ephy_text_selection, GTK_TYPE_WIDGET)

static void update (EphyTextSelection *self);

/* The page */

/* How large a pixel of the page is here. WebKitGTK makes a page larger with the
 * size of the text of the system, apart from its own zoom. */
static double
get_zoom (EphyTextSelection *self)
{
  int dpi = 0;

  g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-xft-dpi", &dpi, NULL);

  return webkit_web_view_get_zoom_level (WEBKIT_WEB_VIEW (self->web_view)) * (dpi > 0 ? dpi / 1024. / 96 : 1);
}

static void
call_page (EphyTextSelection   *self,
           const char          *script,
           GAsyncReadyCallback  callback)
{
  webkit_web_view_evaluate_javascript (WEBKIT_WEB_VIEW (self->web_view), script, -1,
                                       ephy_embed_shell_get_guid (ephy_embed_shell_get_default ()),
                                       NULL, self->cancellable, callback, self);
}

static char *
format_point (EphyTextSelection *self,
              const char        *method,
              double             x,
              double             y)
{
  char x_text[G_ASCII_DTOSTR_BUF_SIZE];
  char y_text[G_ASCII_DTOSTR_BUF_SIZE];
  double zoom = get_zoom (self);

  /* A script always has a point in its numbers */
  g_ascii_formatd (x_text, sizeof (x_text), "%.2f", x / zoom);
  g_ascii_formatd (y_text, sizeof (y_text), "%.2f", y / zoom);

  return g_strdup_printf ("ephyTextSelection.%s(%s, %s)", method, x_text, y_text);
}

static void send_finger (EphyTextSelection *self);

static void
finger_sent_cb (GObject      *source,
                GAsyncResult *result,
                gpointer      user_data)
{
  EphyTextSelection *self;
  g_autoptr (GError) error = NULL;
  g_autoptr (JSCValue) value = webkit_web_view_evaluate_javascript_finish (WEBKIT_WEB_VIEW (source), result, &error);

  /* The widget may be gone */
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;

  self = user_data;
  self->is_asking = FALSE;
  if (self->has_next && self->dragging)
    send_finger (self);
}

static void
send_finger (EphyTextSelection *self)
{
  g_autofree char *script = NULL;

  self->has_next = self->is_asking;
  if (self->is_asking)
    return;

  self->is_asking = TRUE;
  script = format_point (self, "dragTo", self->finger.x, self->finger.y);
  call_page (self, script, finger_sent_cb);
}

/* The bar */

static void
hide_bar (EphyTextSelection *self)
{
  g_clear_handle_id (&self->bar_id, g_source_remove);
  gtk_popover_popdown (GTK_POPOVER (self->bar));
}

static void
show_bar_cb (gpointer user_data)
{
  EphyTextSelection *self = user_data;
  graphene_rect_t *start = &self->edges[START].line;
  graphene_rect_t *end = &self->edges[END].line;
  int width = gtk_widget_get_width (GTK_WIDGET (self));
  int height = gtk_widget_get_height (GTK_WIDGET (self));
  double top = MAX (start->origin.y, 0);
  double bottom = end->origin.y + end->size.height;
  gboolean is_one_line = fabs (start->origin.y - end->origin.y) < start->size.height / 2;
  double left = is_one_line ? MIN (start->origin.x, end->origin.x) : 0;
  double right = is_one_line ? MAX (start->origin.x, end->origin.x) : width;
  GdkRectangle rect;

  self->bar_id = 0;

  /* The selection is scrolled away */
  if (!gtk_widget_get_mapped (GTK_WIDGET (self)) || bottom <= 0 || top >= height)
    return;

  /* The handles are below the text */
  for (int i = 0; i < N_ENDS; i++) {
    graphene_rect_t bounds;

    if (gtk_widget_get_child_visible (self->handles[i]) &&
        gtk_widget_compute_bounds (gtk_widget_get_first_child (self->handles[i]), GTK_WIDGET (self), &bounds)) {
      top = MIN (top, bounds.origin.y);
      bottom = MAX (bottom, bounds.origin.y + bounds.size.height);
    }
  }
  bottom = MIN (bottom, height);

  left = CLAMP (left, 0, width - 1);
  right = CLAMP (right, left + 1, width);
  rect.x = left;
  rect.width = right - left;
  rect.y = top;
  rect.height = MAX (bottom - top, 1);

  /* All of the page is selected: there is no place beside it */
  if (rect.y < 60 && height - bottom < 60) {
    rect.y = height / 2;
    rect.height = 1;
  }

  gtk_popover_set_pointing_to (GTK_POPOVER (self->bar), &rect);
  gtk_popover_popup (GTK_POPOVER (self->bar));
}

static void
queue_bar (EphyTextSelection *self,
           guint              time)
{
  g_clear_handle_id (&self->bar_id, g_source_remove);
  if (self->bar_wanted && self->has_selection && self->by_touch && !self->dragging)
    self->bar_id = g_timeout_add_once (time, show_bar_cb, self);
}

static void
editing_command (EphyTextSelection *self,
                 const char        *command)
{
  webkit_web_view_execute_editing_command (WEBKIT_WEB_VIEW (self->web_view), command);
}

static void
cut_cb (EphyTextSelection *self)
{
  self->bar_wanted = FALSE;
  hide_bar (self);
  editing_command (self, WEBKIT_EDITING_COMMAND_CUT);
}

static void
copy_cb (EphyTextSelection *self)
{
  self->bar_wanted = FALSE;
  hide_bar (self);
  editing_command (self, WEBKIT_EDITING_COMMAND_COPY);
}

static void
paste_cb (EphyTextSelection *self)
{
  self->bar_wanted = FALSE;
  hide_bar (self);
  editing_command (self, WEBKIT_EDITING_COMMAND_PASTE);
}

static void
select_all_cb (EphyTextSelection *self)
{
  hide_bar (self);
  editing_command (self, WEBKIT_EDITING_COMMAND_SELECT_ALL);
  queue_bar (self, REST_TIME);
}

static void
search_text_cb (GObject      *source,
                GAsyncResult *result,
                gpointer      user_data)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (JSCValue) value = webkit_web_view_evaluate_javascript_finish (WEBKIT_WEB_VIEW (source), result, &error);
  g_autofree char *text = NULL;

  if (!value || !jsc_value_is_string (value))
    return;

  text = jsc_value_to_string (value);
  g_strstrip (text);
  if (*text)
    gtk_widget_activate_action (GTK_WIDGET (user_data), "popup.search-selection", "s", text);
}

static void
search_cb (EphyTextSelection *self)
{
  self->bar_wanted = FALSE;
  hide_bar (self);
  call_page (self, "ephyTextSelection.text()", search_text_cb);
}

static GtkWidget *
add_button (EphyTextSelection *self,
            GtkWidget         *box,
            const char        *icon_name,
            const char        *label,
            GCallback          callback)
{
  GtkWidget *button = gtk_button_new_from_icon_name (icon_name);

  gtk_widget_set_tooltip_text (button, label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  /* A field would lose the keyboard */
  gtk_widget_set_focus_on_click (button, FALSE);
  g_signal_connect_swapped (button, "clicked", callback, self);
  gtk_box_append (GTK_BOX (box), button);

  return button;
}

static GtkWidget *
create_bar (EphyTextSelection *self)
{
  GtkWidget *bar = gtk_popover_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);

  gtk_widget_add_css_class (bar, "touch-selection");
  gtk_widget_add_css_class (bar, "page-selection");
  gtk_popover_set_autohide (GTK_POPOVER (bar), FALSE);
  gtk_popover_set_position (GTK_POPOVER (bar), GTK_POS_TOP);
  gtk_accessible_update_property (GTK_ACCESSIBLE (bar), GTK_ACCESSIBLE_PROPERTY_LABEL, _("Selected Text"), -1);

  gtk_widget_add_css_class (box, "linked");
  gtk_popover_set_child (GTK_POPOVER (bar), box);

  self->cut_button = add_button (self, box, "edit-cut-symbolic", _("Cut"), G_CALLBACK (cut_cb));
  self->copy_button = add_button (self, box, "edit-copy-symbolic", _("Copy"), G_CALLBACK (copy_cb));
  self->paste_button = add_button (self, box, "edit-paste-symbolic", _("Paste"), G_CALLBACK (paste_cb));
  add_button (self, box, "edit-select-all-symbolic", _("Select All"), G_CALLBACK (select_all_cb));
  self->search_button = add_button (self, box, "system-search-symbolic", _("Search the Web"), G_CALLBACK (search_cb));

  return bar;
}

/* The handles */

static void
update (EphyTextSelection *self)
{
  gboolean is_shown = self->has_selection && self->by_touch;

  if (!is_shown)
    hide_bar (self);

  for (int i = 0; i < N_ENDS; i++) {
    /* The one under the finger stays, or the drag would end */
    gboolean is_dragged = self->dragging && self->dragged == (End)i;
    graphene_rect_t *line = &self->edges[i].line;
    /* The page is larger than this when it is zoomed in */
    gboolean is_inside = line->origin.x > -2 && line->origin.x < gtk_widget_get_width (GTK_WIDGET (self)) + 2 &&
                         line->origin.y + line->size.height / 2 >= 0 &&
                         line->origin.y + line->size.height / 2 <= gtk_widget_get_height (GTK_WIDGET (self));
    gboolean visible = is_shown && ((self->edges[i].visible && is_inside) || is_dragged);

    gtk_widget_set_child_visible (self->handles[i], visible);
  }

  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static double
get_number (JSCValue   *object,
            const char *name)
{
  g_autoptr (JSCValue) value = jsc_value_object_get_property (object, name);
  double number = jsc_value_to_double (value);

  /* The numbers come from the process of the page */
  return isfinite (number) ? CLAMP (number, -1e6, 1e6) : 0;
}

static gboolean
get_boolean (JSCValue   *object,
             const char *name)
{
  g_autoptr (JSCValue) value = jsc_value_object_get_property (object, name);

  return jsc_value_to_boolean (value);
}

static void
read_edge (EphyTextSelection *self,
           Edge              *edge,
           JSCValue          *value)
{
  double zoom = get_zoom (self);

  graphene_rect_init (&edge->line,
                      get_number (value, "x") * zoom, get_number (value, "y") * zoom,
                      0, MAX (get_number (value, "height"), 0) * zoom);
  edge->visible = get_boolean (value, "visible");
  edge->rtl = get_boolean (value, "rtl");
}

static void
forget_selection (EphyTextSelection *self)
{
  self->has_selection = FALSE;
  self->dragging = FALSE;
  self->bar_wanted = FALSE;
  update (self);
}

/**
 * ephy_text_selection_handle_report:
 * @self: an #EphyTextSelection
 * @report: what text_selection.js said: where the ends of the selection are,
 *   or an empty object if nothing is selected
 */
void
ephy_text_selection_handle_report (EphyTextSelection *self,
                                   JSCValue          *report)
{
  g_autoptr (JSCValue) start = NULL;
  g_autoptr (JSCValue) end = NULL;
  g_autoptr (JSCValue) dragged = NULL;
  g_autofree char *dragged_name = NULL;
  gboolean editable;
  gboolean secret;

  g_assert (EPHY_IS_TEXT_SELECTION (self));

  start = jsc_value_object_get_property (report, "start");
  end = jsc_value_object_get_property (report, "end");
  if (!jsc_value_is_object (start) || !jsc_value_is_object (end)) {
    forget_selection (self);
    return;
  }

  read_edge (self, &self->edges[START], start);
  read_edge (self, &self->edges[END], end);

  editable = get_boolean (report, "editable");
  secret = get_boolean (report, "secret");
  gtk_widget_set_visible (self->cut_button, editable && !secret);
  gtk_widget_set_visible (self->copy_button, !secret);
  gtk_widget_set_visible (self->paste_button, editable);
  gtk_widget_set_visible (self->search_button,
                          !secret && ephy_embed_shell_get_mode (ephy_embed_shell_get_default ()) != EPHY_EMBED_SHELL_MODE_APPLICATION);

  dragged = jsc_value_object_get_property (report, "dragged");
  dragged_name = jsc_value_to_string (dragged);
  if (strcmp (dragged_name, "start") == 0)
    self->dragged = START;
  else if (strcmp (dragged_name, "end") == 0)
    self->dragged = END;

  if (!self->has_selection)
    self->bar_wanted = TRUE;
  self->has_selection = TRUE;

  update (self);
  hide_bar (self);
  queue_bar (self, REST_TIME);
}

/**
 * ephy_text_selection_set_by_touch:
 * @self: an #EphyTextSelection
 * @by_touch: whether the last input was a finger, not a mouse or a key
 */
void
ephy_text_selection_set_by_touch (EphyTextSelection *self,
                                  gboolean           by_touch)
{
  g_assert (EPHY_IS_TEXT_SELECTION (self));

  if (self->by_touch == by_touch)
    return;

  self->by_touch = by_touch;
  if (!by_touch)
    update (self);
}

static void
end_drag (EphyTextSelection *self)
{
  if (!self->dragging)
    return;

  /* Where the finger was last, even if the page is still busy with a point before */
  if (self->has_next) {
    g_autofree char *script = format_point (self, "dragTo", self->finger.x, self->finger.y);

    self->has_next = FALSE;
    call_page (self, script, NULL);
  }
  call_page (self, "ephyTextSelection.endDrag()", NULL);

  self->dragging = FALSE;
  self->bar_wanted = TRUE;
  update (self);
  queue_bar (self, REST_TIME);
}

static void
move_to (EphyTextSelection *self,
         double             x,
         double             y)
{
  graphene_point_init (&self->finger, x + self->grab_offset.x, y + self->grab_offset.y);
  send_finger (self);
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
drag_begin_cb (EphyTextSelection *self,
               double             x,
               double             y)
{
  for (int i = 0; i < N_ENDS; i++) {
    graphene_rect_t *line = &self->edges[i].line;
    GtkWidget *picked = gtk_widget_pick (GTK_WIDGET (self), x, y, GTK_PICK_DEFAULT);

    if (!picked || !(picked == self->handles[i] || gtk_widget_is_ancestor (picked, self->handles[i])))
      continue;

    gtk_gesture_set_state (self->drag, GTK_EVENT_SEQUENCE_CLAIMED);
    self->dragging = TRUE;
    self->moved = FALSE;
    self->dragged = i;
    graphene_point_init (&self->grab_offset, line->origin.x - x, line->origin.y + line->size.height / 2 - y);
    graphene_point_init (&self->finger, line->origin.x, line->origin.y + line->size.height / 2);
    call_page (self, i == START ? "ephyTextSelection.beginDrag('start')" : "ephyTextSelection.beginDrag('end')", NULL);
    return;
  }

  gtk_gesture_set_state (self->drag, GTK_EVENT_SEQUENCE_DENIED);
}

static void
drag_update_cb (EphyTextSelection *self,
                double             offset_x,
                double             offset_y)
{
  double x;
  double y;

  if (!self->dragging || !gtk_gesture_drag_get_start_point (GTK_GESTURE_DRAG (self->drag), &x, &y))
    return;

  if (!self->moved && fabs (offset_x) < 3 && fabs (offset_y) < 3)
    return;

  self->moved = TRUE;
  hide_bar (self);
  move_to (self, x + offset_x, y + offset_y);
}

/* A long press on the page selects a word, and the finger may go on from there.
 * WebKit does something else after a long press, a menu when the finger leaves.
 * That is still right where the page says there is no word. */
static void
held_cb (GObject      *source,
         GAsyncResult *result,
         gpointer      user_data)
{
  EphyTextSelection *self;
  g_autoptr (GError) error = NULL;
  g_autoptr (JSCValue) value = webkit_web_view_evaluate_javascript_finish (WEBKIT_WEB_VIEW (source), result, &error);
  double x;
  double y;

  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;

  self = user_data;
  if (!value || !jsc_value_to_boolean (value))
    return;

  /* The finger is gone, or it is another one */
  if (!self->hold_sequence || !gtk_gesture_get_point (self->long_press, self->hold_sequence, &x, &y)) {
    call_page (self, "ephyTextSelection.endDrag()", NULL);
    return;
  }

  gtk_gesture_set_state (self->long_press, GTK_EVENT_SEQUENCE_CLAIMED);
  self->dragging = TRUE;
  self->moved = FALSE;
  self->dragged = END;
  graphene_point_init (&self->grab_offset, 0, 0);
  graphene_point_init (&self->finger, x, y);
  update (self);
}

static void
long_pressed_cb (EphyTextSelection *self,
                 double             x,
                 double             y)
{
  g_autofree char *script = format_point (self, "hold", x, y);

  self->hold_sequence = gtk_gesture_get_last_updated_sequence (self->long_press);
  call_page (self, script, held_cb);
}

static void
long_press_update_cb (EphyTextSelection *self,
                      GdkEventSequence  *sequence)
{
  double x;
  double y;

  if (!self->dragging || sequence != self->hold_sequence ||
      !gtk_gesture_get_point (self->long_press, sequence, &x, &y))
    return;

  /* A finger that rests is never quite still */
  if (!self->moved && !gtk_drag_check_threshold (GTK_WIDGET (self), self->finger.x, self->finger.y, x, y))
    return;

  self->moved = TRUE;
  move_to (self, x, y);
}

static void
long_press_end_cb (EphyTextSelection *self,
                   GdkEventSequence  *sequence)
{
  if (sequence != self->hold_sequence)
    return;

  self->hold_sequence = NULL;
  end_drag (self);
}

/* To a dialog or the address: the bar would be on top of it */
static void
focus_left_cb (EphyTextSelection *self)
{
  GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (self));

  /* It is only the window that is not active */
  if (root && gtk_root_get_focus (root) == GTK_WIDGET (self->web_view))
    return;

  self->bar_wanted = FALSE;
  hide_bar (self);
}

static gboolean
event_cb (EphyTextSelection *self,
          GdkEvent          *event)
{
  GdkDevice *device = gdk_event_get_device (event);

  switch ((int)gdk_event_get_event_type (event)) {
    case GDK_TOUCH_BEGIN:
      ephy_text_selection_set_by_touch (self, TRUE);
      hide_bar (self);
      break;
    case GDK_TOUCH_END:
    case GDK_TOUCH_CANCEL:
      queue_bar (self, REST_TIME);
      break;
    case GDK_BUTTON_PRESS:
      if (!device || gdk_device_get_source (device) != GDK_SOURCE_TOUCHSCREEN)
        ephy_text_selection_set_by_touch (self, FALSE);
      break;
    case GDK_KEY_PRESS:
      ephy_text_selection_set_by_touch (self, FALSE);
      break;
    default:
      break;
  }

  return GDK_EVENT_PROPAGATE;
}

static void
message_received_cb (EphyTextSelection *self,
                     JSCValue          *message)
{
  g_autoptr (JSCValue) page_id = jsc_value_object_get_property (message, "pageID");
  g_autoptr (JSCValue) report = NULL;

  /* Pages that belong together share the content manager */
  if (jsc_value_to_double (page_id) != webkit_web_view_get_page_id (WEBKIT_WEB_VIEW (self->web_view)))
    return;

  report = jsc_value_object_get_property (message, "report");
  ephy_text_selection_handle_report (self, report);
}

static void
load_changed_cb (EphyTextSelection *self,
                 WebKitLoadEvent    load_event)
{
  if (load_event == WEBKIT_LOAD_COMMITTED)
    forget_selection (self);
}

static void
allocate_handle (EphyTextSelection *self,
                 End                end,
                 int                width,
                 int                height)
{
  GtkWidget *handle = self->handles[end];
  GtkWidget *contents = gtk_widget_get_first_child (handle);
  const Edge *edge = &self->edges[end];
  double x = edge->line.origin.x;
  double line_height = edge->line.size.height;
  /* It hangs outside of the selection */
  gboolean is_left = (end == START) != edge->rtl;
  gboolean is_above;
  int handle_width;
  int handle_height;
  int contents_height;
  int margin;
  int padding;
  GskTransform *transform = NULL;

  gtk_widget_remove_css_class (handle, is_left ? "bottom" : "top");
  gtk_widget_add_css_class (handle, is_left ? "top" : "bottom");
  gtk_widget_measure (handle, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &handle_width, NULL, NULL);
  gtk_widget_measure (handle, GTK_ORIENTATION_VERTICAL, -1, NULL, &handle_height, NULL, NULL);
  gtk_widget_measure (contents, GTK_ORIENTATION_VERTICAL, -1, NULL, &contents_height, NULL, NULL);
  padding = (handle_height - contents_height) / 2;

  /* The text goes from character to character, the handle stays under the
   * finger, but not far from the text */
  if (self->dragging && self->moved && self->dragged == end)
    x = CLAMP (self->finger.x, x - line_height / 2, x + line_height / 2);

  margin = (handle_width - contents_height) / 2;
  x = is_left ? x - contents_height : x;
  x = CLAMP (x, 0, MAX (width - contents_height, 0)) - margin;

  /* No room below the line, as above the keyboard: upside down above it */
  is_above = edge->line.origin.y + line_height + contents_height > height && edge->line.origin.y > contents_height;
  if (is_above) {
    transform = gsk_transform_translate (transform, &GRAPHENE_POINT_INIT (x, edge->line.origin.y + padding));
    transform = gsk_transform_scale (transform, 1, -1);
  } else {
    transform = gsk_transform_translate (transform, &GRAPHENE_POINT_INIT (x, edge->line.origin.y + line_height - padding));
  }

  gtk_widget_allocate (handle, handle_width, handle_height, -1, transform);
}

static void
ephy_text_selection_size_allocate (GtkWidget *widget,
                                   int        width,
                                   int        height,
                                   int        baseline)
{
  EphyTextSelection *self = EPHY_TEXT_SELECTION (widget);

  for (int i = 0; i < N_ENDS; i++) {
    if (gtk_widget_get_child_visible (self->handles[i]))
      allocate_handle (self, i, width, height);
  }

  gtk_popover_present (GTK_POPOVER (self->bar));
}

/* The page is under this */
static gboolean
ephy_text_selection_contains (GtkWidget *widget,
                              double     x,
                              double     y)
{
  return FALSE;
}

static void
ephy_text_selection_dispose (GObject *object)
{
  EphyTextSelection *self = EPHY_TEXT_SELECTION (object);

  g_cancellable_cancel (self->cancellable);
  g_clear_handle_id (&self->bar_id, g_source_remove);
  for (int i = 0; i < N_ENDS; i++)
    g_clear_pointer (&self->handles[i], gtk_widget_unparent);
  g_clear_pointer (&self->bar, gtk_widget_unparent);

  G_OBJECT_CLASS (ephy_text_selection_parent_class)->dispose (object);
}

static void
ephy_text_selection_finalize (GObject *object)
{
  EphyTextSelection *self = EPHY_TEXT_SELECTION (object);

  g_clear_object (&self->cancellable);

  G_OBJECT_CLASS (ephy_text_selection_parent_class)->finalize (object);
}

static void
ephy_text_selection_class_init (EphyTextSelectionClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = ephy_text_selection_dispose;
  object_class->finalize = ephy_text_selection_finalize;
  widget_class->size_allocate = ephy_text_selection_size_allocate;
  widget_class->contains = ephy_text_selection_contains;
}

static void
ephy_text_selection_init (EphyTextSelection *self)
{
  self->cancellable = g_cancellable_new ();

  for (int i = 0; i < N_ENDS; i++) {
    GtkWidget *contents = g_object_new (GTK_TYPE_BOX, "css-name", "contents", NULL);

    self->handles[i] = g_object_new (GTK_TYPE_BOX,
                                     "css-name", HANDLE_CSS_NAME,
                                     "accessible-role", GTK_ACCESSIBLE_ROLE_PRESENTATION,
                                     NULL);
    gtk_widget_set_hexpand (contents, TRUE);
    gtk_box_append (GTK_BOX (self->handles[i]), contents);
    gtk_widget_set_child_visible (self->handles[i], FALSE);
    gtk_widget_set_parent (self->handles[i], GTK_WIDGET (self));
  }

  self->bar = create_bar (self);
  gtk_widget_set_parent (self->bar, GTK_WIDGET (self));

  self->drag = gtk_gesture_drag_new ();
  g_signal_connect_swapped (self->drag, "drag-begin", G_CALLBACK (drag_begin_cb), self);
  g_signal_connect_swapped (self->drag, "drag-update", G_CALLBACK (drag_update_cb), self);
  g_signal_connect_swapped (self->drag, "drag-end", G_CALLBACK (end_drag), self);
  g_signal_connect_swapped (self->drag, "cancel", G_CALLBACK (end_drag), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->drag));
}

/**
 * ephy_text_selection_new:
 * @web_view: the page, which has to be under the new widget at the same place
 */
GtkWidget *
ephy_text_selection_new (EphyWebView *web_view)
{
  EphyTextSelection *self = g_object_new (EPHY_TYPE_TEXT_SELECTION, NULL);
  GtkEventController *controller;

  self->web_view = web_view;

  controller = gtk_event_controller_legacy_new ();
  gtk_event_controller_set_propagation_phase (controller, GTK_PHASE_CAPTURE);
  g_signal_connect_object (controller, "event", G_CALLBACK (event_cb), self, G_CONNECT_SWAPPED);
  gtk_widget_add_controller (GTK_WIDGET (web_view), controller);

  controller = gtk_event_controller_focus_new ();
  g_signal_connect_object (controller, "leave", G_CALLBACK (focus_left_cb), self, G_CONNECT_SWAPPED);
  gtk_widget_add_controller (GTK_WIDGET (web_view), controller);

  /* Not before WebKit: it has to see the end of a touch that it saw begin */
  self->long_press = gtk_gesture_long_press_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->long_press), TRUE);
  g_signal_connect_object (self->long_press, "pressed", G_CALLBACK (long_pressed_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (self->long_press, "update", G_CALLBACK (long_press_update_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (self->long_press, "end", G_CALLBACK (long_press_end_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (self->long_press, "cancel", G_CALLBACK (long_press_end_cb), self, G_CONNECT_SWAPPED);
  gtk_widget_add_controller (GTK_WIDGET (web_view), GTK_EVENT_CONTROLLER (self->long_press));

  g_signal_connect_object (web_view, "load-changed",
                           G_CALLBACK (load_changed_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (web_view, "web-process-terminated",
                           G_CALLBACK (forget_selection), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (webkit_web_view_get_user_content_manager (WEBKIT_WEB_VIEW (web_view)),
                           "script-message-received::textSelection",
                           G_CALLBACK (message_received_cb), self, G_CONNECT_SWAPPED);

  return GTK_WIDGET (self);
}
