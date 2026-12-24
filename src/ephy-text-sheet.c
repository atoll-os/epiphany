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

#include <glib/gi18n.h>

/* WebKitGTK has no handles to select text in a page with a finger. A text view
 * has them. */

static void
copy_cb (GtkTextView *view,
         GtkWidget   *button)
{
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (view);
  GtkWidget *sheet = gtk_widget_get_ancestor (button, ADW_TYPE_DIALOG);
  g_autofree char *text = NULL;
  GtkTextIter start;
  GtkTextIter end;

  if (!gtk_text_buffer_get_selection_bounds (buffer, &start, &end))
    gtk_text_buffer_get_bounds (buffer, &start, &end);

  text = gtk_text_buffer_get_text (buffer, &start, &end, FALSE);
  gdk_clipboard_set_text (gtk_widget_get_clipboard (GTK_WIDGET (view)), text);

  adw_dialog_close (ADW_DIALOG (sheet));
}

/* A text view selects a word only for a double tap */
static void
long_pressed_cb (GtkTextView *view,
                 double       x,
                 double       y,
                 GtkGesture  *gesture)
{
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (view);
  GtkTextIter start;
  GtkTextIter end;
  int buffer_x;
  int buffer_y;

  gtk_text_view_window_to_buffer_coords (view, GTK_TEXT_WINDOW_WIDGET, x, y, &buffer_x, &buffer_y);
  gtk_text_view_get_iter_at_location (view, &start, buffer_x, buffer_y);
  if (!gtk_text_iter_inside_word (&start))
    return;

  end = start;
  if (!gtk_text_iter_starts_word (&start))
    gtk_text_iter_backward_word_start (&start);
  gtk_text_iter_forward_word_end (&end);
  gtk_text_buffer_select_range (buffer, &start, &end);

  /* The text view would put the cursor where the finger leaves, and the selection would be gone */
  gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_CLAIMED);
}

/**
 * ephy_text_sheet_new:
 * @text: a text of a page
 *
 * Creates a sheet to copy the part of @text that is selected there, or all of it.
 */
AdwDialog *
ephy_text_sheet_new (const char *text)
{
  AdwDialog *sheet = adw_dialog_new ();
  GtkWidget *toolbar_view = adw_toolbar_view_new ();
  GtkWidget *header_bar = adw_header_bar_new ();
  GtkWidget *button = gtk_button_new_with_mnemonic (_("_Copy"));
  GtkWidget *scrolled_window = gtk_scrolled_window_new ();
  GtkWidget *view = gtk_text_view_new ();
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (GTK_TEXT_VIEW (view));
  GtkGesture *long_press = gtk_gesture_long_press_new ();
  GtkTextIter start;

  gtk_text_view_set_editable (GTK_TEXT_VIEW (view), FALSE);
  gtk_text_view_set_cursor_visible (GTK_TEXT_VIEW (view), FALSE);
  gtk_text_view_set_wrap_mode (GTK_TEXT_VIEW (view), GTK_WRAP_WORD_CHAR);
  gtk_text_view_set_left_margin (GTK_TEXT_VIEW (view), 18);
  gtk_text_view_set_right_margin (GTK_TEXT_VIEW (view), 18);
  gtk_text_view_set_top_margin (GTK_TEXT_VIEW (view), 12);
  gtk_text_view_set_bottom_margin (GTK_TEXT_VIEW (view), 24);
  gtk_widget_add_css_class (view, "inline");
  gtk_accessible_update_property (GTK_ACCESSIBLE (view),
                                  GTK_ACCESSIBLE_PROPERTY_LABEL, _("Text"),
                                  -1);

  gtk_text_buffer_set_text (buffer, text, -1);
  /* The gestures of the text view would keep the touch for themselves */
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (long_press), GTK_PHASE_CAPTURE);
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (long_press), TRUE);
  g_signal_connect_swapped (long_press, "pressed", G_CALLBACK (long_pressed_cb), view);
  gtk_widget_add_controller (view, GTK_EVENT_CONTROLLER (long_press));

  /* The beginning has to be in sight, not the end */
  gtk_text_buffer_get_start_iter (buffer, &start);
  gtk_text_buffer_place_cursor (buffer, &start);

  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scrolled_window), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scrolled_window), TRUE);
  /* Room for the handles and the menu of a selection, also for a single line */
  gtk_scrolled_window_set_min_content_height (GTK_SCROLLED_WINDOW (scrolled_window), 200);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled_window), view);

  gtk_widget_add_css_class (button, "suggested-action");
  g_signal_connect_object (button, "clicked", G_CALLBACK (copy_cb), view, G_CONNECT_SWAPPED);
  adw_header_bar_pack_start (ADW_HEADER_BAR (header_bar), button);

  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar_view), header_bar);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar_view), scrolled_window);

  adw_dialog_set_title (sheet, _("Text"));
  adw_dialog_set_content_width (sheet, 360);
  adw_dialog_set_child (sheet, toolbar_view);
  adw_dialog_set_focus (sheet, view);

  return sheet;
}

/**
 * ephy_text_sheet_get_context_menu_text:
 * @context_menu: the menu of a page
 *
 * Gets the text around what is pressed, which the web process extension puts
 * into the menu.
 *
 * Returns: (nullable): the text, %NULL if there is none or the extension did
 *   not say anything
 */
char *
ephy_text_sheet_get_context_menu_text (WebKitContextMenu *context_menu)
{
  GVariant *user_data = webkit_context_menu_get_user_data (context_menu);
  char *text = NULL;

  if (user_data)
    g_variant_lookup (user_data, "Text", "s", &text);

  return text;
}
