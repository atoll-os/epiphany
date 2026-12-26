# Atoll's patches to GNOME Web

`atoll-51` is upstream's [epiphany](https://gitlab.gnome.org/GNOME/epiphany) tag `51.3` (the version in Debian sid)
plus the commits below, rebased onto every upstream tag. WebKitGTK is Debian's, without changes. Every commit is written
so that it could go upstream; offering one there is done by hand, not by an agent.

| Commit | From | State |
| --- | --- | --- |
| window: Keep Back and Forward right after overlays | Atoll | carried, a plain bug fix |
| history-dialog: Fit in 360 px | Atoll | carried, a plain bug fix |
| Show the menus as a sheet in narrow windows | Atoll | carried |
| Move the bars with the finger in narrow windows | Atoll | carried |
| window: Offer to undo closing a tab in the overview | Atoll | carried |
| Update German translation | Atoll | carried |
| menu-sheet: Leave out what cannot be done now | Atoll | carried |
| Show links and images as a sheet on a long press | Atoll | carried |
| search-engine: Show only the term of a suggestion | Atoll | carried |
| Put the search in the page at the bottom when narrow | Atoll | carried |
| bottom-bars: Stay when the page does not scroll | Atoll | carried |
| bookmarks-dialog: Keep the title below the buttons | Atoll | carried |
| Swipe a tab away in the overview | Atoll | carried |
| embed-utils: Find the embed at any depth | Atoll | carried, no change in behaviour |
| Pull down a page to reload it in narrow windows | Atoll | carried, needs Priel; off without it |
| Make room above an on-screen keyboard | Atoll | carried |
| window: Offer to open a finished download | Atoll | carried |
| download-widget: Do not free the download's error | Atoll | carried, a plain bug fix |
| Show the downloads as a sheet in narrow windows | Atoll | carried |
| snapshot-service: Keep the shape of narrow pages | Atoll | carried, a plain bug fix |
| about: Show the overview in two columns when narrow | Atoll | carried |
| about: Fit the list of web apps in narrow windows | Atoll | carried |
| window: Tell when a web app was installed | Atoll | carried |
| tests: Leave the web view test beside its neighbour | Atoll | carried, belongs to the web app message |
| pull-refresh: Pull only after the page's yes | Atoll | carried, needs Priel 0.0.6 |
| Show the menus with Priel's sheet | Atoll | carried, needs Priel; popovers without it |
| menu-sheet: Follow the menu while open | Atoll | carried, needs Priel 0.0.7 |
| Show names of search engines as they are | Atoll | carried; upstream's popover shows "&amp;" too (file by hand) |
| window: Forget the link after a long press | Atoll | carried |
| Copy text of a page with a finger | Atoll | carried, needs Priel for the sheet |
| bookmark-properties: Fit large text in 360 px | Atoll | carried, a plain bug fix |
| encoding-row: Shorten names that do not fit | Atoll | carried, a plain bug fix |
| about: Center the title of the empty overview | Atoll | carried, a plain bug fix |
| tests: Give the first downloads more time | Atoll | carried, belongs to the sheet for the downloads |
| tests: Look longer for the memory of the bar | Atoll | carried, belongs to the sheet for the downloads |
| text-sheet: Do without an answer of the page | Atoll | carried, belongs to the text to copy |
| Keep the text to copy whole at half characters | Atoll | carried, belongs to the text to copy |
| Offer no text that a page protects | Atoll | carried, belongs to the text to copy |
| Show handles at the ends of selected text | Atoll | carried |
| tests: Start Web beside a running one | Atoll | carried, belongs to the web app message |
| tests: Wait for a state instead of a time | Atoll | carried, belongs to the changes that the tests cover |
| tests: Wait until the tab overview is open | Atoll | carried, belongs to the swipe in the overview |
| tab-swipe: Close no tab while the overview moves | Atoll | carried until libadwaita is fixed, see below |
| menu-sheet: Leave out the keyboard shortcuts | Atoll | carried, needs Priel |
| window: Name the sheets after their menus | Atoll | carried, needs Priel |
| window: Make header buttons 44 px when narrow | Atoll | carried, needs Priel 0.0.9 |
| docs: Describe Atoll's changes | Atoll | stays here |

What they change and why is in [docs/atoll-mobile.md](docs/atoll-mobile.md).

## Upstream (libadwaita, file by hand)

`AdwTabOverview` (1.10.0, `src/adw-tab-overview.c`) writes to a freed thumbnail when the selected tab is closed or pinned
right after the overview started to open or close. `transition_thumbnail` is a plain pointer. `open_animation_done_cb()`
calls `adw_tab_thumbnail_fade_in()` with it after 400 ms, but `AdwTabGrid` has removed the thumbnail after 200 ms.
`adw_tab_overview_set_open()` uses the pointer too when it is called again in that time. A weak pointer, and no fade
without a thumbnail, would do.

The smallest case, with a view that has two pages in a mapped window and animations on:

```c
adw_tab_overview_set_open (overview, TRUE);
adw_tab_view_close_page (view, adw_tab_view_get_selected_page (view));
/* or: adw_tab_view_set_page_pinned (view, adw_tab_view_get_selected_page (view), TRUE); */
```

400 ms later: "adw_tab_thumbnail_fade_in: assertion 'ADW_IS_TAB_THUMBNAIL (self)' failed", or a crash. With
`MALLOC_PERTURB_=165`, 31 of 32 runs failed when this came up to 150 ms after opening, and 0 of 48 from 200 ms on.

## Tests

`meson test` covers the new code: `test-ephy-bottom-bars` (hiding and coming back, the site on the thin line also for
hostile addresses, the focus of the address, what stays while typing, the swipe in both writing directions, a tab that is closed during a
swipe), `test-ephy-site-menu-button` (names of search engines with "&", also in the message of a failure), `test-ephy-tab-swipe` (closing, going back, a page that asks first, two swipes in a row, pinned tabs, closing while the overview opens or closes), `test-ephy-tab-overview` (the same in Web's window, with the button and with a page that answers late),
`test-ephy-screen-keyboard` (which change of size is a
keyboard), `test-ephy-downloads-sheet` (order, a download that is removed, clearing with one still running, a failed one shown twice, the bar freed while the sheet is there), `test-ephy-thumbnail` (the shape of the picture for narrow, wide and short pages), `test-ephy-web-app-toast` (what the message says and launches), `test-ephy-text-selection-script` (what a finger selects and where the ends are, in WebKit: text, fields, frames, scrolling), `test-ephy-text-selection` (the handles and the bar), `test-ephy-pull-refresh-script` (which touches a page
leaves to the browser, in WebKit) and, with Priel, `test-ephy-menu-sheet` (what is left out, submenus, the zoom and the address, activation), `test-ephy-touch-targets` (the buttons of the tab overview and of a dialog are 44 px, the address at the bottom and a wide window stay as they are), `test-ephy-text-sheet` (which text belongs to what is pressed, half characters, a page that does not answer, what is copied) and `test-ephy-pull-refresh` (nothing is pulled without the page's
yes). They call the widgets directly; touches are not part of them. "File helpers test" fails when it runs as root, with and without these commits: root can delete what the
test expects to be protected.
