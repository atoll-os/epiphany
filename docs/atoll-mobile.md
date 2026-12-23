# Web on a phone

What Atoll changes in GNOME Web 51 for a phone, and why. Measured at 360x780 logical pixels in German, with local pages
made for the test; the pictures are on the `media` branch. A window wider than 600 px keeps upstream's layout.

Upstream already puts the address and the buttons at the bottom of a narrow window. This builds on that.

## What gets in the way

| On a phone I want to | Web 51.3 |
| --- | --- |
| see more of the page while reading | only the buttons go away, at once; the address stays |
| go to the next tab | by way of the overview |
| open the menu | a popover cut off at the right, rows of 32 px with keyboard shortcuts |
| find something in the menu | there are two, one behind the address |
| take back closing a tab | only in the menu |
| look at the history | the dialog is 374 px wide and cut off |
| see whether I can go back | the button is wrong after the bookmarks or the tab overview |

## What changes in a narrow window

| Change | Second way |
| --- | --- |
| The address and the buttons follow the finger out of the window, and come back when the page scrolls up. A line with the host stays | tap the line, Ctrl+L, or change the tab |
| Swipe on the address for the next tab or the one before | the overview, Ctrl+Page Down |
| Both menus in one sheet from the bottom. The button in the address shows the part for the page | F10 |
| "Tab closed" with Undo in the overview | "Reopen Closed Tab" in the menu, Ctrl+Shift+T |
| The history fits; the button that clears it has only its icon | - |

For wide windows too: Back and Forward are right after the bookmarks or the tab overview were closed.

The sheets fit at 150 % text size, and the swipe is mirrored for languages that are written from right to left.

## Left out for now

Planned next: closing a tab with a swipe in the overview, a sheet for a long press on links and pictures, pull to refresh
(Priel, behind the option `priel`), the search in the page at the bottom, and shorter suggestions.

## Known limits

- A page that is too short to scroll hides the bars all the same; a swipe down or a tap on the line brings them back.
- While swiping to another tab only the address moves, not the page.
- The address looks pressed while it is swiped.
- The buttons in the address are 34 px high, the ones below it 48 px.
- Held sideways, a phone is 780 px wide and gets the layout for wide windows.
