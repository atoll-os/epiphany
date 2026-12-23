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

#include "ephy-download-widget.h"
#include "ephy-downloads-manager.h"
#include "ephy-embed-shell.h"

#include <glib/gi18n.h>

/**
 * EphyDownloadsSheet:
 *
 * The downloads in a sheet, for narrow windows. EphyDownloadsPopover shows the
 * same in a wide one.
 */

struct _EphyDownloadsSheet {
  AdwDialog parent_instance;

  GtkListBox *list;
  GtkWidget *clear_button;
};

G_DEFINE_FINAL_TYPE (EphyDownloadsSheet, ephy_downloads_sheet, ADW_TYPE_DIALOG)

static EphyDownloadsManager *
get_manager (void)
{
  return ephy_embed_shell_get_downloads_manager (ephy_embed_shell_get_default ());
}

static void
update_clear_button (EphyDownloadsSheet *self)
{
  gboolean has_finished = FALSE;

  for (GList *l = ephy_downloads_manager_get_downloads (get_manager ()); l && !has_finished; l = l->next)
    has_finished = !ephy_download_is_active (l->data);

  gtk_widget_set_sensitive (self->clear_button, has_finished);
}

static void
add_download (EphyDownloadsSheet *self,
              EphyDownload       *download)
{
  GtkWidget *row = gtk_list_box_row_new ();
  GtkWidget *widget = ephy_download_widget_new (download);

  gtk_widget_set_margin_top (widget, 12);
  gtk_widget_set_margin_bottom (widget, 12);
  gtk_widget_set_margin_start (widget, 12);
  gtk_widget_set_margin_end (widget, 12);
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), widget);
  gtk_list_box_prepend (self->list, row);

  g_signal_connect_object (download, "completed",
                           G_CALLBACK (update_clear_button), self, G_CONNECT_SWAPPED | G_CONNECT_AFTER);
  g_signal_connect_object (download, "error",
                           G_CALLBACK (update_clear_button), self, G_CONNECT_SWAPPED | G_CONNECT_AFTER);
}

static void
download_added_cb (EphyDownloadsSheet *self,
                   EphyDownload       *download)
{
  add_download (self, download);
  update_clear_button (self);
}

static void
download_removed_cb (EphyDownloadsSheet *self,
                     EphyDownload       *download)
{
  GtkListBoxRow *row;

  for (int i = 0; (row = gtk_list_box_get_row_at_index (self->list, i)); i++) {
    EphyDownloadWidget *widget = EPHY_DOWNLOAD_WIDGET (gtk_list_box_row_get_child (row));

    if (ephy_download_widget_get_download (widget) == download) {
      gtk_list_box_remove (self->list, GTK_WIDGET (row));
      break;
    }
  }

  update_clear_button (self);

  if (!gtk_list_box_get_row_at_index (self->list, 0))
    adw_dialog_close (ADW_DIALOG (self));
}

static void
row_activated_cb (EphyDownloadsSheet *self,
                  GtkListBoxRow      *row)
{
  EphyDownloadWidget *widget = EPHY_DOWNLOAD_WIDGET (gtk_list_box_row_get_child (row));
  EphyDownload *download = ephy_download_widget_get_download (widget);

  if (!ephy_download_succeeded (download))
    return;

  ephy_download_do_download_action (download, EPHY_DOWNLOAD_ACTION_OPEN);
  adw_dialog_close (ADW_DIALOG (self));
}

static void
clear_cb (EphyDownloadsSheet *self)
{
  g_autoptr (GList) downloads = g_list_copy (ephy_downloads_manager_get_downloads (get_manager ()));

  for (GList *l = downloads; l; l = l->next) {
    if (!ephy_download_is_active (l->data))
      ephy_downloads_manager_remove_download (get_manager (), l->data);
  }
}

static void
ephy_downloads_sheet_class_init (EphyDownloadsSheetClass *klass)
{
}

static void
ephy_downloads_sheet_init (EphyDownloadsSheet *self)
{
  GtkWidget *toolbar_view = adw_toolbar_view_new ();
  GtkWidget *header_bar = adw_header_bar_new ();
  GtkWidget *scrolled_window = gtk_scrolled_window_new ();

  self->list = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_list_box_set_selection_mode (self->list, GTK_SELECTION_NONE);
  gtk_widget_set_valign (GTK_WIDGET (self->list), GTK_ALIGN_START);
  gtk_widget_set_margin_top (GTK_WIDGET (self->list), 6);
  gtk_widget_set_margin_bottom (GTK_WIDGET (self->list), 24);
  gtk_widget_set_margin_start (GTK_WIDGET (self->list), 12);
  gtk_widget_set_margin_end (GTK_WIDGET (self->list), 12);
  gtk_widget_add_css_class (GTK_WIDGET (self->list), "boxed-list");
  g_signal_connect_object (self->list, "row-activated",
                           G_CALLBACK (row_activated_cb), self, G_CONNECT_SWAPPED);

  self->clear_button = gtk_button_new_with_mnemonic (_("_Clear All"));
  g_signal_connect_object (self->clear_button, "clicked",
                           G_CALLBACK (clear_cb), self, G_CONNECT_SWAPPED);
  adw_header_bar_pack_start (ADW_HEADER_BAR (header_bar), self->clear_button);

  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scrolled_window),
                                  GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scrolled_window), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled_window), GTK_WIDGET (self->list));

  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar_view), header_bar);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar_view), scrolled_window);

  adw_dialog_set_title (ADW_DIALOG (self), _("Downloads"));
  adw_dialog_set_content_width (ADW_DIALOG (self), 400);
  adw_dialog_set_child (ADW_DIALOG (self), toolbar_view);

  /* The newest is first in both lists */
  for (GList *l = g_list_last (ephy_downloads_manager_get_downloads (get_manager ())); l; l = l->prev)
    add_download (self, l->data);
  update_clear_button (self);

  g_signal_connect_object (get_manager (), "download-added",
                           G_CALLBACK (download_added_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (get_manager (), "download-removed",
                           G_CALLBACK (download_removed_cb), self, G_CONNECT_SWAPPED);
}

AdwDialog *
ephy_downloads_sheet_new (void)
{
  return g_object_new (EPHY_TYPE_DOWNLOADS_SHEET, NULL);
}

GtkListBox *
ephy_downloads_sheet_get_list (EphyDownloadsSheet *self)
{
  g_assert (EPHY_IS_DOWNLOADS_SHEET (self));

  return self->list;
}
