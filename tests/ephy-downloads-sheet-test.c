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
#include "ephy-downloads-sheet.h"

#include "ephy-action-bar.h"
#include "ephy-download-widget.h"
#include "ephy-downloads-manager.h"
#include "ephy-file-helpers.h"
#include "ephy-shell.h"

#include <libsoup/soup.h>

typedef struct {
  GtkWidget *window;
  AdwDialog *sheet;
  EphyDownload *first;
  EphyDownload *second;
} Fixture;

static SoupServer *server;
static char *base_uri;

static EphyDownloadsManager *
get_manager (void)
{
  return ephy_embed_shell_get_downloads_manager (ephy_embed_shell_get_default ());
}

static void
server_cb (SoupServer        *soup_server,
           SoupServerMessage *message,
           const char        *path,
           GHashTable        *query,
           gpointer           data)
{
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "text/plain", SOUP_MEMORY_STATIC, "text", 4);

  /* Never ends */
  if (g_str_equal (path, "/slow"))
    soup_message_headers_set_encoding (soup_server_message_get_response_headers (message), SOUP_ENCODING_CHUNKED);
  else
    soup_message_body_complete (soup_server_message_get_response_body (message));
}

static void
iterate (guint milliseconds)
{
  gint64 end = g_get_monotonic_time () + milliseconds * 1000;

  while (g_get_monotonic_time () < end) {
    if (!g_main_context_iteration (NULL, FALSE))
      g_usleep (1000);
  }
}

static EphyDownload *
start_download (const char *path)
{
  g_autofree char *uri = g_strconcat (base_uri, path, NULL);
  EphyDownload *download = ephy_download_new_for_uri (uri);

  ephy_download_set_suggested_destination (download, ephy_file_tmp_dir (), path);
  ephy_download_disable_desktop_notification (download);
  ephy_downloads_manager_add_download (get_manager (), download);

  return download;
}

static int
count_rows (Fixture *fixture)
{
  GtkListBox *list = ephy_downloads_sheet_get_list (EPHY_DOWNLOADS_SHEET (fixture->sheet));
  int n = 0;

  while (gtk_list_box_get_row_at_index (list, n))
    n++;

  return n;
}

static EphyDownload *
get_download (Fixture *fixture,
              int      index)
{
  GtkListBox *list = ephy_downloads_sheet_get_list (EPHY_DOWNLOADS_SHEET (fixture->sheet));
  GtkListBoxRow *row = gtk_list_box_get_row_at_index (list, index);

  return ephy_download_widget_get_download (EPHY_DOWNLOAD_WIDGET (gtk_list_box_row_get_child (row)));
}

static void
set_up (Fixture       *fixture,
        gconstpointer  data)
{
  fixture->first = start_download ("first");
  fixture->second = start_download ("second");
  /* The first one also starts WebKit's network process, which takes seconds on a busy machine */
  for (int i = 0; i < 1000 && ephy_downloads_manager_has_active_downloads (get_manager ()); i++)
    iterate (20);
  g_assert_true (ephy_download_succeeded (fixture->first));
  g_assert_true (ephy_download_succeeded (fixture->second));

  fixture->window = adw_window_new ();
  gtk_window_set_default_size (GTK_WINDOW (fixture->window), 360, 600);
  gtk_window_present (GTK_WINDOW (fixture->window));

  fixture->sheet = ephy_downloads_sheet_new ();
  g_object_add_weak_pointer (G_OBJECT (fixture->sheet), (gpointer *)&fixture->sheet);
  adw_dialog_present (fixture->sheet, fixture->window);
  iterate (500);
}

static void
tear_down (Fixture       *fixture,
           gconstpointer  data)
{
  GList *downloads = ephy_downloads_manager_get_downloads (get_manager ());

  while (downloads) {
    ephy_downloads_manager_remove_download (get_manager (), downloads->data);
    downloads = ephy_downloads_manager_get_downloads (get_manager ());
  }

  gtk_window_destroy (GTK_WINDOW (fixture->window));
  g_object_unref (fixture->first);
  g_object_unref (fixture->second);
}

static void
test_order (Fixture       *fixture,
            gconstpointer  data)
{
  g_autoptr (EphyDownload) third = NULL;

  g_assert_cmpint (count_rows (fixture), ==, 2);
  g_assert_true (get_download (fixture, 0) == fixture->second);
  g_assert_true (get_download (fixture, 1) == fixture->first);

  third = start_download ("third");
  g_assert_cmpint (count_rows (fixture), ==, 3);
  g_assert_true (get_download (fixture, 0) == third);
}

static void
test_remove (Fixture       *fixture,
             gconstpointer  data)
{
  ephy_downloads_manager_remove_download (get_manager (), fixture->second);
  g_assert_cmpint (count_rows (fixture), ==, 1);
  g_assert_true (get_download (fixture, 0) == fixture->first);
  g_assert_nonnull (fixture->sheet);

  /* Nothing is left to show */
  ephy_downloads_manager_remove_download (get_manager (), fixture->first);
  iterate (1000);
  g_assert_null (fixture->sheet);
}

static GtkWidget *
find_button (GtkWidget  *widget,
             const char *label)
{
  if (GTK_IS_BUTTON (widget) && g_strcmp0 (gtk_button_get_label (GTK_BUTTON (widget)), label) == 0)
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *button = find_button (child, label);

    if (button)
      return button;
  }

  return NULL;
}

static void
test_clear (Fixture       *fixture,
            gconstpointer  data)
{
  GtkWidget *button = find_button (GTK_WIDGET (fixture->sheet), "_Clear All");
  g_autoptr (EphyDownload) slow = start_download ("slow");

  /* A download that is still running stays */
  g_assert_nonnull (button);
  g_assert_true (gtk_widget_get_sensitive (button));
  g_signal_emit_by_name (button, "clicked");
  g_assert_cmpint (count_rows (fixture), ==, 1);
  g_assert_true (get_download (fixture, 0) == slow);
  g_assert_false (gtk_widget_get_sensitive (button));

  ephy_download_cancel (slow);
  iterate (300);
}

static void
test_failed (Fixture       *fixture,
             gconstpointer  data)
{
  /* Nothing listens there */
  g_autoptr (EphyDownload) failed = ephy_download_new_for_uri ("http://127.0.0.1:1/");
  g_autoptr (GError) copy = NULL;
  GError *error = NULL;

  ephy_download_disable_desktop_notification (failed);
  ephy_downloads_manager_add_download (get_manager (), failed);
  for (int i = 0; i < 200 && ephy_download_is_active (failed); i++)
    iterate (20);
  g_assert_true (ephy_download_failed (failed, &error));
  copy = g_error_copy (error);

  /* Showing it leaves the error to the download */
  for (int i = 0; i < 2; i++) {
    AdwDialog *sheet = g_object_ref_sink (ephy_downloads_sheet_new ());

    g_object_unref (sheet);
    g_assert_true (g_error_matches (error, copy->domain, copy->code));
    g_assert_cmpstr (error->message, ==, copy->message);
  }
}

/* Fills memory of all the sizes that something of at least @size bytes may have had. Returns the block with @address.
 * That place may be part of a larger free one by now, so it can take a few rounds. */
static guchar *
reuse_memory (GPtrArray *blocks,
              gsize      size,
              gpointer   address)
{
  guchar *found = NULL;

  for (int round = 0; round < 30 && !found; round++) {
    for (gsize n = size; n < size + 2048; n += 16) {
      for (int i = 0; i < 8; i++) {
        guchar *block = g_malloc (n);

        memset (block, 0xaa, n);
        g_ptr_array_add (blocks, block);
        if ((guchar *)address >= block && (guchar *)address + size <= block + n)
          found = block;
      }
    }
  }

  return found;
}

static void
test_action_bar (Fixture       *fixture,
                 gconstpointer  data)
{
  EphyWindow *ephy_window = ephy_window_new ();
  EphyActionBar *bar = ephy_action_bar_new (ephy_window);
  GtkWidget *window = adw_window_new ();
  g_autoptr (GPtrArray) blocks = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GListModel) dialogs = NULL;
  gpointer address = bar;
  AdwDialog *sheet;
  GTypeQuery query;

  gtk_window_set_default_size (GTK_WINDOW (window), 360, 600);
  adw_window_set_content (ADW_WINDOW (window), GTK_WIDGET (bar));
  gtk_window_present (GTK_WINDOW (window));
  iterate (300);

  /* Asking twice shows one sheet */
  g_signal_emit_by_name (get_manager (), "show-downloads", NULL);
  iterate (300);
  g_signal_emit_by_name (get_manager (), "show-downloads", NULL);
  dialogs = adw_window_get_dialogs (ADW_WINDOW (window));
  g_assert_cmpuint (g_list_model_get_n_items (dialogs), ==, 1);
  sheet = g_object_ref (adw_window_get_visible_dialog (ADW_WINDOW (window)));
  g_assert_true (EPHY_IS_DOWNLOADS_SHEET (sheet));
  g_object_add_weak_pointer (G_OBJECT (sheet), (gpointer *)&sheet);

  /* The bar goes first: the sheet must not write to where it was */
  g_object_add_weak_pointer (G_OBJECT (bar), (gpointer *)&bar);
  adw_window_set_content (ADW_WINDOW (window), NULL);
  g_assert_null (bar);
  g_type_query (EPHY_TYPE_ACTION_BAR, &query);
  g_assert_nonnull (reuse_memory (blocks, query.instance_size, address));

  g_clear_object (&dialogs);
  gtk_window_destroy (GTK_WINDOW (window));
  iterate (300);
  g_object_unref (sheet);
  g_assert_null (sheet);
  for (guint i = 0; i < query.instance_size; i++)
    g_assert_cmphex (((guchar *)address)[i], ==, 0xaa);

  gtk_window_destroy (GTK_WINDOW (ephy_window));
}

int
main (int   argc,
      char *argv[])
{
  g_autoptr (GError) error = NULL;
  g_autoslist (GUri) uris = NULL;
  int ret;

  gtk_test_init (&argc, &argv);

  /* Pages and downloads warn without a keyring */
  g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);

  if (!ephy_file_helpers_init (NULL, EPHY_FILE_HELPERS_TESTING_MODE | EPHY_FILE_HELPERS_ENSURE_EXISTS, NULL))
    g_error ("Something wrong happened with ephy_file_helpers_init()");

  _ephy_shell_create_instance (EPHY_EMBED_SHELL_MODE_TEST);
  g_assert_true (g_application_register (G_APPLICATION (ephy_embed_shell_get_default ()), NULL, NULL));

  server = soup_server_new (NULL, NULL);
  soup_server_add_handler (server, NULL, server_cb, NULL, NULL);
  soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error);
  g_assert_no_error (error);
  uris = soup_server_get_uris (server);
  base_uri = g_uri_to_string (uris->data);

  g_test_add ("/src/ephy-downloads-sheet/order", Fixture, NULL, set_up, test_order, tear_down);
  g_test_add ("/src/ephy-downloads-sheet/remove", Fixture, NULL, set_up, test_remove, tear_down);
  g_test_add ("/src/ephy-downloads-sheet/clear", Fixture, NULL, set_up, test_clear, tear_down);
  g_test_add ("/src/ephy-downloads-sheet/failed", Fixture, NULL, set_up, test_failed, tear_down);
  g_test_add ("/src/ephy-downloads-sheet/action-bar", Fixture, NULL, set_up, test_action_bar, tear_down);

  ret = g_test_run ();

  g_free (base_uri);
  g_object_unref (server);
  ephy_file_helpers_shutdown ();

  return ret;
}
