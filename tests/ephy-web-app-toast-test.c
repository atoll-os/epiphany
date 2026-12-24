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
#include "ephy-window.h"

static GtkWidget *
find_widget (GtkWidget  *widget,
             GType       type,
             const char *property,
             const char *value)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type)) {
    g_autofree char *text = NULL;

    g_object_get (widget, property, &text, NULL);
    if (g_strcmp0 (text, value) == 0)
      return widget;
  }

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_widget (child, type, property, value);

    if (found)
      return found;
  }

  return NULL;
}

static void
test_toast (void)
{
  EphyWindow *window = ephy_window_new ();
  GtkWidget *label;
  GtkWidget *button;
  GVariant *target;

  ephy_window_show_web_app_toast (window, "org.example.App", "Tide & <b>Time</b>");

  /* The name is shown as it is */
  label = find_widget (GTK_WIDGET (window), GTK_TYPE_LABEL, "label", "“Tide & <b>Time</b>” is ready");
  g_assert_nonnull (label);
  g_assert_false (gtk_label_get_use_markup (GTK_LABEL (label)));

  button = find_widget (GTK_WIDGET (window), GTK_TYPE_BUTTON, "label", "Launch");
  g_assert_nonnull (button);
  g_assert_cmpstr (gtk_actionable_get_action_name (GTK_ACTIONABLE (button)), ==, "app.launch-app");
  target = gtk_actionable_get_action_target_value (GTK_ACTIONABLE (button));
  g_assert_cmpstr (g_variant_get_string (target, NULL), ==, "org.example.App");
  g_assert_true (g_action_group_has_action (G_ACTION_GROUP (ephy_embed_shell_get_default ()), "launch-app"));

  gtk_window_destroy (GTK_WINDOW (window));
}

int
main (int   argc,
      char *argv[])
{
  int ret;

  gtk_test_init (&argc, &argv);

  /* Web warns without a keyring */
  g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);

  if (!ephy_file_helpers_init (NULL, EPHY_FILE_HELPERS_TESTING_MODE | EPHY_FILE_HELPERS_ENSURE_EXISTS, NULL))
    g_error ("Something wrong happened with ephy_file_helpers_init()");

  _ephy_shell_create_instance (EPHY_EMBED_SHELL_MODE_BROWSER);
  /* Tests run at the same time on one bus. The second would be a remote instance, without the actions that a window needs */
  g_application_set_flags (G_APPLICATION (ephy_embed_shell_get_default ()),
                           g_application_get_flags (G_APPLICATION (ephy_embed_shell_get_default ())) | G_APPLICATION_NON_UNIQUE);
  g_assert_true (g_application_register (G_APPLICATION (ephy_embed_shell_get_default ()), NULL, NULL));

  g_test_add_func ("/src/ephy-window/web-app-toast", test_toast);

  ret = g_test_run ();

  ephy_file_helpers_shutdown ();

  return ret;
}
