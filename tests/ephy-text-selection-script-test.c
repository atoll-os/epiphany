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

/* text_selection.js, in a page of its own */

#include "config.h"

#include <gtk/gtk.h>
#include <webkit/webkit.h>

typedef struct {
  const char *name;
  const char *body;
  const char *script;   /* returns a text */
  const char *result;
} SelectionTest;

/* All characters of Monospace have the same width */
#define STYLE "<style>* { margin: 0 } body { font: 20px/30px monospace } input, textarea { font: inherit; padding: 5px; border: 3px solid }</style>"
#define LINES "<div id='lines'></div><script>document.getElementById ('lines').innerHTML = '<p>ten</p>'.repeat (90)</script>"
#define TALL "<p style='height: 3000px'>y</p>"

static const SelectionTest selection_tests[] = {
  { "hold", "<p>one two three</p>", "hold (find ('two'), 5); return selected ()", "two" },
  { "hold-first-letter", "<p>one two three</p>", "hold (find ('two'), 5, 0.1); return selected ()", "two" },
  { "hold-last-letter", "<p>one two three</p>", "hold (find ('two'), 6, 0.9); return selected ()", "two" },
  { "hold-styled-word", "<p>one t<b>w</b>o three</p>", "hold (find ('o three'), 0); return selected ()", "two" },
  { "hold-umlaut", "<p>eine F\303\244hre legt ab</p>", "hold (find ('hre'), 8); return selected ()", "F\303\244hre" },
  { "hold-beside", "<p>one</p>", "return String (selection.hold (300, 15)) + selected ()", "false" },
  { "hold-link", "<p><a href='#'>one <b>two</b></a></p>", "return String (hold (find ('two'), 1)) + selected ()", "false" },
  { "hold-button", "<button>one</button>", "return String (hold (find ('one'), 1)) + selected ()", "false" },
  { "hold-not-selectable", "<p style='-webkit-user-select: none'>one</p>", "return String (hold (find ('one'), 1)) + selected ()", "false" },
  { "hold-handled", "<p>one</p>", "touch ('touchstart', true); await rest (); return String (hold (find ('one'), 1)) + selected ()", "false" },
  { "hold-other-touch-handled", "<p>one</p>",
    "touch ('touchstart', true); await rest (); touch ('touchstart', false); await rest (); return String (hold (find ('one'), 1))", "true" },
  { "ends", "<p>one two three</p>",
    "hold (find ('two'), 5); const { start, end } = last ();"
    "return [columns (start.x), columns (end.x), start.height > 10, start.visible, end.visible, start.rtl, last ().editable].join ()",
    "4,7,true,true,true,false,false" },
  { "drag-end", "<p>one two three</p>", "hold (find ('two'), 5); drag ('end', find ('three'), 10); return selected () + ',' + last ().dragged", "two th,end" },
  { "drag-start", "<p>one two three</p>", "hold (find ('two'), 5); drag ('start', find ('one'), 1); return selected () + ',' + last ().dragged", "ne two,start" },
  { "drag-end-across", "<p>one two three</p>", "hold (find ('two'), 5); drag ('end', find ('one'), 1); return selected () + ',' + last ().dragged", "ne ,start" },
  { "drag-start-across", "<p>one two three</p>", "hold (find ('two'), 5); drag ('start', find ('three'), 10); return selected () + ',' + last ().dragged", " th,end" },
  { "drag-to-other-end", "<p>one two three</p>", "hold (find ('two'), 5); drag ('end', find ('two'), 6); move (find ('two'), 4); return selected ()", "tw" },
  { "drag-to-not-selectable", "<p>one two</p><p style='-webkit-user-select: none'>three</p>", "hold (find ('two'), 5); drag ('end', find ('three'), 2); return selected ()", "two" },
  { "drag-to-field", "<p>one two</p><input value='three'>", "hold (find ('two'), 5); const { x, y } = box ('input'); selection.beginDrag ('end'); selection.dragTo (x + 40, y + 20); return selected ()", "two" },
  { "hold-and-move", "<p>one two three</p>", "hold (find ('two'), 5); move (find ('three'), 10); return selected ()", "two th" },
  { "hold-and-move-back", "<p>one two three</p>", "hold (find ('two'), 5); move (find ('one'), 1); return selected ()", "ne two" },
  { "hold-and-return", "<p>one two three</p>", "hold (find ('two'), 5); move (find ('three'), 10); move (find ('two'), 5); return selected ()", "two" },
  /* 4 px below the line is still that line, 10 px are not */
  { "line-slack", "<p>one two</p><p>six ten</p>",
    "hold (find ('two'), 5); selection.beginDrag ('end'); const w = width ();"
    "selection.dragTo (7 * w, 15); selection.dragTo (6 * w, 33); const near = selected (); selection.dragTo (6 * w, 40); return near + ',' + selected ()",
    "tw,two\nsix te" },
  { "scroll-down", "<p>one two</p>" TALL, "hold (find ('two'), 5); selection.beginDrag ('end'); selection.dragTo (20, innerHeight - 2); const scrolled = await until (() => scrollY > 50); selection.endDrag (); await rest (); const z = scrollY; await rest (); return [scrolled, z === scrollY].join ()", "true,true" },
  { "scroll-up", TALL "<p>one two</p>", "scrollTo (0, 5000); hold (find ('two'), 5); const y = scrollY; selection.beginDrag ('start'); selection.dragTo (20, 2); return String (await until (() => y - scrollY > 50))", "true" },
  { "no-scroll-in-the-middle", "<p>one two</p>" TALL, "hold (find ('two'), 5); selection.beginDrag ('end'); selection.dragTo (20, innerHeight / 2); await rest (300); return String (scrollY)", "0" },
  /* The end is not left behind in a part that scrolls by itself */
  { "scroll-past-inner", "<p>one two</p><div style='height: 60px; overflow: auto'><p>six</p>" TALL "</div>" LINES,
    "hold (find ('two'), 5); selection.beginDrag ('end'); selection.dragTo (20, 60); selection.dragTo (20, innerHeight - 2);"
    "return [await until (() => scrollY > 50), await until (() => last ().end.y > 200)].join ()", "true,true" },
  { "scroll-inner", "<div style='height: 100px; overflow: auto'><p>one two</p>" TALL "</div>" TALL,
    "hold (find ('two'), 5); selection.beginDrag ('end'); selection.dragTo (20, 300);"
    "return [await until (() => document.querySelector ('div').scrollTop > 50), scrollY].join ()", "true,0" },
  { "stuck-header", "<p style='position: fixed; top: 0; left: 0; right: 0; height: 60px; background: white'>head</p>" TALL "<p>one two</p>",
    "scrollTo (0, 5000); hold (find ('two'), 5); selection.beginDrag ('start'); selection.dragTo (20, 10); await rest (300);"
    "return String (selected ().includes ('head')) + (last ().start.y >= 55 || !last ().start.visible)", "falsetrue" },
  { "under-stuck-footer", "<p>one two</p><p style='position: fixed; top: 0; left: 0; right: 0; height: 60px'>head</p>",
    "touch ('touchstart', false); getSelection ().selectAllChildren (document.body); await rest (); return String (last ().start.visible) + last ().end.visible", "falsetrue" },
  { "scrolled-away", "<p>one two</p>" TALL, "hold (find ('two'), 5); selection.endDrag (); scrollTo (0, 20); await rest (); const y = last ().start.y; scrollTo (0, 900); await rest (); return [y < 0, last ().start.visible].join ()", "true,false" },
  { "scrolled-away-inside", "<div style='height: 60px; overflow: auto'><p>one two</p>" TALL "</div>", "hold (find ('two'), 5); selection.endDrag (); document.querySelector ('div').scrollTop = 25; await rest (); return String (last ().start.visible)", "false" },
  { "gone", "<p>one two</p>", "hold (find ('two'), 5); selection.endDrag (); getSelection ().removeAllRanges (); await rest (); return String (last ().start)", "undefined" },
  { "double-tap", "<p>one two</p>", "touch ('touchstart', false); getSelection ().setBaseAndExtent (find ('two'), 4, find ('two'), 7); await rest (); return String (columns (last ().start.x))", "4" },
  { "mouse", "<p>one two</p>", "getSelection ().setBaseAndExtent (find ('two'), 4, find ('two'), 7); await rest (); return String (reports.length)", "0" },
  { "select-all", "<p>one</p>\n<img width='9' height='9'>\n<p>two</p>\n<script></script>\n",
    "touch ('touchstart', false); document.execCommand ('selectAll'); await rest (); const { start, end } = last (); return [columns (start.x), columns (end.x), end.y > start.y].join ()", "0,3,true" },
  { "emoji", "<p>a \360\237\230\200\360\237\230\200</p>", "touch ('touchstart', false); const node = find ('a'); getSelection ().setBaseAndExtent (node, 2, node, 6); await rest (); return String (last ().end.x - last ().start.x > 20)", "true" },
  { "rtl", "<p dir='rtl'>\327\251\327\234\327\225\327\235 \327\242\327\225\327\234\327\235</p>",
    "hold (find ('\327\251'), 1); const { start, end } = last (); return [selected ().length, start.x > end.x, start.rtl, Math.round (start.x) === innerWidth].join ()", "4,true,true,true" },
  { "input", "<input value='one two three'>",
    "const w = width (), { x, y } = box ('input'); selection.hold (x + 8 + 5.5 * w, y + 20); const { start, end, editable, secret } = last ();"
    "return [selected (), (start.x - x - 8) / w, (end.x - x - 8) / w, start.visible, end.visible, editable, secret].map (value => typeof value === 'number' ? Math.round (value * 10) / 10 : value).join ()",
    "two,4,7,true,true,true,false" },
  { "input-drag", "<input value='one two three'>",
    "const w = width (), { x, y } = box ('input'); selection.hold (x + 8 + 5.5 * w, y + 20); selection.beginDrag ('start'); selection.dragTo (x + 8 + 1.1 * w, y + 200); return selected ()", "ne two" },
  { "input-across", "<input value='one two three'>",
    "const w = width (), { x, y } = box ('input'); selection.hold (x + 8 + 5.5 * w, y + 20); selection.beginDrag ('start'); selection.dragTo (x + 8 + 10.1 * w, y + 20); return selected () + last ().dragged", " thend" },
  { "input-empty", "<input>", "const { x, y } = box ('input'); return String (selection.hold (x + 20, y + 20))", "false" },
  { "input-read-only", "<input readonly value='one'>", "const { x, y } = box ('input'); selection.hold (x + 20, y + 20); return String (last ().editable)", "false" },
  { "input-scrolled", "<input size='5' value='one two three four five'>",
    "const input = document.querySelector ('input'); touch ('touchstart', false); input.focus (); input.setSelectionRange (4, 7); input.scrollLeft = 6 * width (); await rest ();"
    "const { start, end } = last (); return [start.visible, end.visible].join ()", "false,true" },
  { "input-scrolls", "<input size='5' value='one two three four five'>",
    "const { x, y, width: w } = box ('input'); selection.hold (x + 10, y + 20); selection.beginDrag ('end'); selection.dragTo (x + w + 20, y + 20); await until (() => selected ().endsWith ('five')); return selected ()", "one two three four five" },
  { "password", "<input type='password' value='one two'>", "const { x, y } = box ('input'); selection.hold (x + 20, y + 20); return [last ().secret, selection.text ()].join ()", "true," },
  { "textarea", "<textarea cols='20' rows='4'>one two\nsix ten\nred</textarea>",
    "const w = width (), { x, y } = box ('textarea'); selection.hold (x + 8 + 5.5 * w, y + 8 + 45); const { start, end } = last ();"
    "return [selected (), Math.round ((start.x - x - 8) / w), Math.round ((end.x - x - 8) / w), Math.abs (start.y + start.height / 2 - y - 53) < 2, start.visible, end.visible].join ()",
    "ten,4,7,true,true,true" },
  { "textarea-first-line", "<textarea cols='20' rows='4'>one two\nsix ten\nred</textarea>",
    "const w = width (), { x, y } = box ('textarea'); selection.hold (x + 8 + 1.5 * w, y + 8 + 15); const { start, end } = last ();"
    "return [selected (), Math.round ((start.x - x - 8) / w), Math.round ((end.x - x - 8) / w), Math.abs (start.y + start.height / 2 - y - 23) < 2, start.visible, end.visible].join ()",
    "one,0,3,true,true,true" },
  { "textarea-last-line", "<textarea cols='20' rows='4'>one two\nsix ten\nred</textarea>",
    "const w = width (), { x, y } = box ('textarea'); selection.hold (x + 8 + 1.5 * w, y + 8 + 75); const { start, end } = last ();"
    "return [selected (), Math.round ((end.x - x - 8) / w), Math.abs (start.y + start.height / 2 - y - 83) < 2, end.visible].join ()",
    "red,3,true,true" },
  { "textarea-scrolls", "<textarea cols='20' rows='2'>one two\nsix ten\nred\nzoo</textarea>",
    "const w = width (), { x, y } = box ('textarea'); selection.hold (x + 8 + 5.5 * w, y + 8 + 15); const { start, end } = last (); selection.beginDrag ('end'); selection.dragTo (x + 30, y + 200);"
    "await until (() => selected ().endsWith ('zoo')); selection.endDrag (); await rest (); return [selected (), start.visible, end.visible, last ().start.visible, last ().end.visible].join ().replaceAll ('\\n', ' ')",
    "two six ten red zoo,true,true,false,true" },
  { "textarea-wrapped", "<textarea cols='8' rows='4'>one two six ten</textarea>",
    "const w = width (), { x, y } = box ('textarea'); selection.hold (x + 8 + 1.5 * w, y + 8 + 45); const { start, end } = last ();"
    "return [selected (), Math.round ((start.x - x - 8) / w), Math.abs (start.y + start.height / 2 - y - 53) < 2].join ()",
    "six,0,true" },
  { "frame", "<iframe style='margin: 40px 0 0 30px; border: 2px solid; padding: 5px' srcdoc=\"<style>* { margin: 0 } body { font: 20px/30px monospace }</style>one two\"></iframe>",
    "const { x, y } = box ('iframe'), w = width (); const held = selection.hold (x + 7 + 5.5 * w, y + 7 + 15); const { start } = last ();"
    "const alone = frames[0].getSelection ().toString (); selection.beginDrag ('start'); selection.dragTo (x + 7 + 1.1 * w, y + 7 + 15);"
    "return [held, columns (start.x - x - 7), start.y > y, alone, frames[0].getSelection ().toString (), selection.text ()].join ()", "true,4,true,two,ne two,ne two" },
  { "one-in-all-frames", "<p>one two</p><iframe srcdoc='<p>six'></iframe>",
    "const { x, y } = box ('iframe'); hold (find ('two'), 5); selection.endDrag (); selection.hold (x + 15, y + 25); const first = frames[0].getSelection ().toString () + selected ();"
    "hold (find ('two'), 5); return [first, frames[0].getSelection ().toString (), selected ()].join ()", "six,,two" },
  { "frame-of-another-site", "<iframe sandbox srcdoc='<p>six'></iframe>", "const { x, y } = box ('iframe'); return [selection.hold (x + 15, y + 25), reports.length].join ()", "false,0" },
  { "shadow", "<div></div><script>document.querySelector ('div').attachShadow ({ mode: 'open' }).innerHTML = '<p>one two three</p>'</script>",
    "const root = document.querySelector ('div').shadowRoot, node = root.querySelector ('p').firstChild; hold (node, 5); const { start } = last ();"
    "drag ('end', node, 10); const { end } = last (); return [columns (start.x), columns (end.x)].join ()", "4,10" },
  { "editable", "<p>one</p><div contenteditable>two six</div>", "hold (find ('two'), 1); const { editable } = last (); drag ('end', find ('one'), 1); return selected () + editable", "twotrue" },
  { "text-half-character", "<p>x</p>", "find ('x').data = 'a\\ud83d b'; touch ('touchstart', false); getSelection ().selectAllChildren (document.body); await rest (); return String (selection.text ().isWellFormed ()) + selection.text ().length", "true4" },
  { "no-text-in-reports", "<p>one two</p>", "hold (find ('two'), 5); drag ('end', find ('one'), 1); return String (JSON.stringify (reports).includes ('two') || JSON.stringify (reports).includes ('one'))", "false" },
};

typedef struct {
  GMainLoop *loop;
  char *result;
} Answer;

static void
load_changed_cb (WebKitWebView   *view,
                 WebKitLoadEvent  load_event,
                 GMainLoop       *loop)
{
  if (load_event == WEBKIT_LOAD_FINISHED)
    g_main_loop_quit (loop);
}

static void
called_cb (GObject      *source,
           GAsyncResult *result,
           gpointer      user_data)
{
  Answer *answer = user_data;
  g_autoptr (GError) error = NULL;
  g_autoptr (JSCValue) value = NULL;

  value = webkit_web_view_call_async_javascript_function_finish (WEBKIT_WEB_VIEW (source), result, &error);
  g_assert_no_error (error);
  answer->result = jsc_value_to_string (value);
  g_main_loop_quit (answer->loop);
}

static void
test_selection (gconstpointer data)
{
  const SelectionTest *test = data;
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_autoptr (GError) error = NULL;
  g_autofree char *path = NULL;
  g_autofree char *source = NULL;
  g_autofree char *html = NULL;
  g_autofree char *script = NULL;
  g_autofree char *result = NULL;
  Answer answer = { loop, NULL };
  GVariant *arguments;
  GtkWidget *window = gtk_window_new ();
  GtkWidget *view = webkit_web_view_new ();

  path = g_test_build_filename (G_TEST_DIST, "..", "embed", "web-process-extension", "resources", "js", "text_selection.js", NULL);
  g_file_get_contents (path, &source, NULL, &error);
  g_assert_no_error (error);

  gtk_window_set_default_size (GTK_WINDOW (window), 360, 600);
  gtk_window_set_child (GTK_WINDOW (window), view);
  gtk_window_present (GTK_WINDOW (window));

  html = g_strconcat ("<!doctype html>" STYLE "<body>", test->body, NULL);
  g_signal_connect (view, "load-changed", G_CALLBACK (load_changed_cb), loop);
  webkit_web_view_load_html (WEBKIT_WEB_VIEW (view), html, "http://localhost/");
  g_main_loop_run (loop);

  script = g_strdup_printf ("const reports = [];\n"
                            "const install = view => {\n"
                            "  view.eval (source + '; window.EphyTextSelection = EphyTextSelection');\n"
                            "  view.ephyTextSelection = new view.EphyTextSelection (report => reports.push (report));\n"
                            "  for (const frame of view.document.querySelectorAll ('iframe')) {\n"
                            "    if (frame.contentDocument)\n"
                            "      install (frame.contentWindow);\n"
                            "  }\n"
                            "};\n"
                            "install (window);\n"
                            "const selection = window.ephyTextSelection;\n"
                            "const last = () => reports.at (-1) ?? {};\n"
                            "const frame = () => new Promise (requestAnimationFrame);\n"
                            /* Reports come with a frame, and a busy machine draws few */
                            "const rest = async (time = 100) => { await new Promise (resolve => setTimeout (resolve, time)); await frame (); await frame (); };\n"
                            "const until = async test => { for (let i = 0; i < 100 && !test (); i++) await rest (50); return Boolean (test ()); };\n"
                            "const box = name => document.querySelector (name).getBoundingClientRect ();\n"
                            "const selected = () => {\n"
                            "  const field = document.activeElement;\n"
                            "  return field?.value ? field.value.slice (field.selectionStart, field.selectionEnd) : getSelection ().toString ();\n"
                            "};\n"
                            "const width = () => {\n"
                            "  const span = document.body.appendChild (document.createElement ('span'));\n"
                            "  span.textContent = 'x'.repeat (10);\n"
                            "  const { width } = span.getBoundingClientRect ();\n"
                            "  span.remove ();\n"
                            "  return width / 10;\n"
                            "};\n"
                            "const columns = distance => Math.round (distance / width ());\n"
                            "const find = text => {\n"
                            "  const nodes = document.createTreeWalker (document.body, NodeFilter.SHOW_TEXT);\n"
                            "  while (nodes.nextNode () && !nodes.currentNode.data.includes (text));\n"
                            "  return nodes.currentNode;\n"
                            "};\n"
                            "const point = (node, offset, part) => {\n"
                            "  const range = document.createRange ();\n"
                            "  range.setStart (node, offset);\n"
                            "  range.setEnd (node, offset + 1);\n"
                            "  const { left, top, width, height } = range.getBoundingClientRect ();\n"
                            "  return [left + width * part, top + height / 2];\n"
                            "};\n"
                            "const hold = (node, offset, part = 0.5) => selection.hold (...point (node, offset, part));\n"
                            "const move = (node, offset) => selection.dragTo (...point (node, offset, 0.1));\n"
                            "const drag = (end, node, offset) => { selection.beginDrag (end); move (node, offset); };\n"
                            "const touch = (name, prevent) => {\n"
                            "  if (prevent)\n"
                            "    document.body.addEventListener (name, event => event.preventDefault (), { once: true, passive: false });\n"
                            "  document.body.dispatchEvent (new Event (name, { bubbles: true, cancelable: true, composed: true }));\n"
                            "};\n"
                            "%s;", test->script);
  arguments = g_variant_new_parsed ("{'source': <%s>}", source);
  webkit_web_view_call_async_javascript_function (WEBKIT_WEB_VIEW (view), script, -1, arguments, NULL, NULL, NULL, called_cb, &answer);
  g_main_loop_run (loop);

  result = answer.result;
  g_assert_cmpstr (result, ==, test->result);

  gtk_window_destroy (GTK_WINDOW (window));
}

int
main (int   argc,
      char *argv[])
{
  gtk_test_init (&argc, &argv);

  for (guint i = 0; i < G_N_ELEMENTS (selection_tests); i++) {
    g_autofree char *path = g_strconcat ("/embed/text-selection-script/", selection_tests[i].name, NULL);

    g_test_add_data_func (path, &selection_tests[i], test_selection);
  }

  return g_test_run ();
}
