'use strict';

/* Lets the browser put handles at the ends of selected text, and move the ends with them.
 *
 * It is told where the ends are, never what the text is. The text is only handed out by text(), when
 * the user searches for it.
 *
 * A frame does this for itself, and the page passes the finger on to it. In a frame of another site
 * nothing is reported, because it cannot know where in the window it is. Each frame has a class of its
 * own, so what they call of each other is not private. */
var EphyTextSelection = class EphyTextSelection {
    // Things may move without an event: an image that loads, an animation.
    static #CHECK_INTERVAL = 500;
    // Within this distance of an edge a dragged end scrolls.
    static #SCROLL_ZONE = 32;
    static #MAX_SCROLL_STEP = 14;
    static #MAX_NODES = 1000;
    static #MAX_SCROLL_BAR_WIDTH = 48;

    static #PRESSABLE = 'a[href], button, img, picture, svg, video, audio, canvas, select, summary, iframe, input:not([type=text])' +
        ':not([type=search]):not([type=url]):not([type=tel]):not([type=password]):not(:not([type])), [role=button], [role=link]';

    // The frame whose selection the browser knows. Only set in the page itself.
    active = null;

    #send;
    #sent = 'null';
    #scheduled = false;
    #timer = 0;
    #hasTouch = false;
    #touchHandled = false;
    // Open shadow trees that were touched. Without them a selection in there looks empty.
    #shadowRoots = [];
    #drag = null;
    #canvas = null;

    constructor(send)
    {
        this.#send = send;

        const options = { capture: true, passive: true };

        window.addEventListener('touchstart', event => this.#handleTouch(event), options);
        window.addEventListener('touchmove', event => this.#handleTouch(event), options);
        document.addEventListener('selectionchange', () => this.schedule(), options);

        const moved = () => this.#page()?.active?.schedule();
        window.addEventListener('scroll', moved, options);
        window.addEventListener('resize', moved, options);
        window.addEventListener('transitionend', moved, options);
        window.visualViewport?.addEventListener('scroll', moved, options);
        window.visualViewport?.addEventListener('resize', moved, options);
        window.addEventListener('pagehide', () => this.#report(null), options);
    }

    // ---- What the browser calls, in the page itself. Points are in the window, as the reports.

    // Selects the word at a point. False when there is none, or when a long press means something else there.
    hold(x, y)
    {
        const [frame, point] = this.frameAt(this.#fromWindow({ x, y }));

        return frame.holdWord(point);
    }

    beginDrag(end)
    {
        return this.active?.beginDragHere(end) ?? false;
    }

    dragTo(x, y)
    {
        const frame = this.active;

        frame?.dragHere(frame.fromPage(this.#fromWindow({ x, y })));
    }

    endDrag()
    {
        this.active?.endDragHere();
    }

    text()
    {
        return this.active?.textHere() ?? '';
    }

    // ---- Frames

    clear()
    {
        getSelection().removeAllRanges();
        this.#report(null);
    }

    // The one of the page itself, or null in a frame of another site.
    #page()
    {
        let view = window;

        while (view !== view.top) {
            if (!view.frameElement)
                return null;
            view = view.parent;
        }

        return view.ephyTextSelection ?? null;
    }

    static #frameOrigin(frameElement)
    {
        const rect = frameElement.getBoundingClientRect();
        const style = getComputedStyle(frameElement);

        return {
            x: rect.left + frameElement.clientLeft + parseFloat(style.paddingLeft),
            y: rect.top + frameElement.clientTop + parseFloat(style.paddingTop),
        };
    }

    frameAt(point)
    {
        const element = EphyTextSelection.#elementAt(document, point);
        const frame = element?.localName === 'iframe' && element.contentDocument && element.contentWindow.ephyTextSelection;

        if (!frame)
            return [this, point];

        const origin = EphyTextSelection.#frameOrigin(element);

        return frame.frameAt({ x: point.x - origin.x, y: point.y - origin.y });
    }

    fromPage(point)
    {
        const result = { ...point };

        for (let view = window; view !== view.top; view = view.parent) {
            const origin = EphyTextSelection.#frameOrigin(view.frameElement);

            result.x -= origin.x;
            result.y -= origin.y;
        }

        return result;
    }

    #fromWindow({ x, y })
    {
        const { scale, offsetLeft, offsetTop } = window.visualViewport;

        return { x: x / scale + offsetLeft, y: y / scale + offsetTop };
    }

    #toWindow(edge)
    {
        const { scale, offsetLeft, offsetTop } = window.top.visualViewport;
        const origin = this.fromPage({ x: 0, y: 0 });

        return {
            ...edge,
            x: (edge.x - origin.x - offsetLeft) * scale,
            y: (edge.y - origin.y - offsetTop) * scale,
            height: edge.height * scale,
        };
    }

    // ---- Reports

    #handleTouch(event)
    {
        this.#hasTouch = true;
        if (event.type === 'touchstart') {
            this.#touchHandled = false;
            this.#shadowRoots = event.composedPath().filter(node => node instanceof ShadowRoot);
        }

        // The page's own listeners run after the one here.
        setTimeout(() => {
            if (event.defaultPrevented)
                this.#touchHandled = true;
        }, 0);
    }

    schedule()
    {
        // Nobody needs handles for a mouse.
        if (!this.#hasTouch || this.#scheduled)
            return;

        this.#scheduled = true;
        requestAnimationFrame(() => {
            this.#scheduled = false;
            this.#update();
        });
    }

    #update()
    {
        const selection = this.#current();

        this.#report(selection && this.#describe(selection));
    }

    #report(report)
    {
        const page = this.#page();

        if (!page || (!report && page.active !== this))
            return;

        page.active = report ? this : null;
        clearTimeout(this.#timer);
        if (report)
            this.#timer = setTimeout(() => this.#update(), EphyTextSelection.#CHECK_INTERVAL);

        const text = JSON.stringify(report);

        if (text === this.#sent)
            return;

        this.#sent = text;
        this.#send(report ?? {});
    }

    #describe(selection)
    {
        const [start, end] = this.#edges(selection);

        if (!start || !end)
            return null;

        const element = selection.field ?? EphyTextSelection.#elementOf(selection.range.startContainer);

        return {
            start: this.#toWindow(start),
            end: this.#toWindow(end),
            editable: selection.field ? !selection.field.readOnly : element.isContentEditable,
            secret: selection.field?.type === 'password',
            // An end that is dragged past the other one becomes the other one.
            dragged: !this.#drag ? '' : this.#isAtStart(selection) ? 'start' : 'end',
        };
    }

    // ---- The selection

    static #isField(element)
    {
        // Fields for an email address or a number do not tell where their selection is.
        return ['input', 'textarea'].includes(element?.localName) && element.selectionStart !== null && element.selectionStart !== undefined;
    }

    static #elementOf(node)
    {
        return node.nodeType === Node.ELEMENT_NODE ? node : node.parentElement ?? node.getRootNode().host ?? document.documentElement;
    }

    static #parentOf(element)
    {
        return element.assignedSlot ?? element.parentElement ?? element.getRootNode().host ?? null;
    }

    static #elementAt(root, { x, y })
    {
        const element = root.elementFromPoint(x, y);

        return element?.shadowRoot && element.shadowRoot !== root ? EphyTextSelection.#elementAt(element.shadowRoot, { x, y }) ?? element : element;
    }

    #current()
    {
        let field = document.activeElement;

        while (field?.shadowRoot?.activeElement)
            field = field.shadowRoot.activeElement;

        if (EphyTextSelection.#isField(field) && field.selectionStart < field.selectionEnd)
            return { field, start: field.selectionStart, end: field.selectionEnd };

        const selection = getSelection();
        const range = this.#shadowRoots.length
            ? selection.getComposedRanges({ shadowRoots: this.#shadowRoots })[0]
            : selection.rangeCount ? selection.getRangeAt(0) : null;

        return range && !range.collapsed ? { range } : null;
    }

    textHere()
    {
        const selection = this.#current();

        if (!selection || selection.field?.type === 'password')
            return '';

        const text = selection.field ? selection.field.value.slice(selection.start, selection.end) : getSelection().toString();

        // Half a character ends the text on its way to C.
        return text.toWellFormed();
    }

    // What is stuck to the window and covers a point, unless the text is in there itself
    static #stuckAt(point, textElement)
    {
        for (let node = EphyTextSelection.#elementAt(document, point); node; node = EphyTextSelection.#parentOf(node)) {
            if (['fixed', 'sticky'].includes(getComputedStyle(node).position)) {
                for (let parent = textElement; parent; parent = EphyTextSelection.#parentOf(parent)) {
                    if (parent === node)
                        return null;
                }

                return node;
            }
        }

        return null;
    }

    // The part of the window in which an element is seen
    #clip(element)
    {
        const clip = { left: 0, top: 0, right: document.documentElement.clientWidth || innerWidth, bottom: innerHeight };

        for (let node = element; node && node !== document.documentElement; node = EphyTextSelection.#parentOf(node)) {
            const style = getComputedStyle(node);
            const isField = EphyTextSelection.#isField(node);

            if (node === document.body && getComputedStyle(document.documentElement).overflowY === 'visible')
                continue;

            if (!isField && style.overflowX === 'visible' && style.overflowY === 'visible')
                continue;

            const rect = node.getBoundingClientRect();
            const left = rect.left + node.clientLeft;
            const top = rect.top + node.clientTop;

            clip.left = Math.max(clip.left, left);
            clip.top = Math.max(clip.top, top);
            clip.right = Math.min(clip.right, left + node.clientWidth);
            clip.bottom = Math.min(clip.bottom, top + node.clientHeight);
        }

        return clip;
    }

    #edges(selection)
    {
        const element = selection.field ?? EphyTextSelection.#elementOf(selection.range.commonAncestorContainer ?? selection.range.startContainer);
        let edges;

        if (selection.field)
            edges = [this.#fieldEdge(selection.field, selection.start, true), this.#fieldEdge(selection.field, selection.end, false)];
        else
            edges = [this.#rangeEdge(selection.range, true), this.#rangeEdge(selection.range, false)];

        return edges.map(edge => {
            if (!edge)
                return null;

            const { left, top, right, bottom } = this.#clip(edge.element ?? element);
            const middle = edge.y + edge.height / 2;

            return {
                x: edge.x,
                y: edge.y,
                height: edge.height,
                rtl: edge.rtl,
                visible: !edge.hidden && edge.x >= left - 1 && edge.x <= right + 1 && middle >= top && middle <= bottom &&
                    !EphyTextSelection.#stuckAt({ x: edge.x, y: middle }, edge.element),
            };
        });
    }

    static #isRtl(text, element)
    {
        if (/[\p{Script=Hebrew}\p{Script=Arabic}\p{Script=Syriac}\p{Script=Thaana}\p{Script=Nko}\p{Script=Adlam}]/u.test(text))
            return true;
        if (/\p{L}/u.test(text))
            return false;

        return getComputedStyle(element).direction === 'rtl';
    }

    // Where the first or the last visible character of a range is.
    #rangeEdge(range, atStart)
    {
        const { startContainer, startOffset, endContainer, endOffset } = range;
        const part = document.createRange();
        const root = range.commonAncestorContainer ?? (startContainer === endContainer ? startContainer : startContainer.getRootNode());
        const nodes = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
        const [container, offset] = atStart ? [startContainer, startOffset] : [endContainer, endOffset];
        let node = container;

        if (container.nodeType !== Node.TEXT_NODE) {
            // An offset in an element counts its children.
            const child = container.childNodes[atStart ? offset : offset - 1];

            nodes.currentNode = child ?? container;
            if (child && !atStart) {
                while (nodes.lastChild())
                    ;
            }
            node = nodes.currentNode.nodeType === Node.TEXT_NODE ? nodes.currentNode : atStart ? nodes.nextNode() : nodes.previousNode();
        } else
            nodes.currentNode = container;

        for (let i = 0; node && i < EphyTextSelection.#MAX_NODES; i++) {
            const from = node === startContainer ? startOffset : 0;
            const to = node === endContainer ? endOffset : node.length;

            if (from < to) {
                part.setStart(node, from);
                part.setEnd(node, to);
                if (part.getClientRects().length) {
                    const edge = this.#characterEdge(part, node, from, to, atStart);

                    if (edge)
                        return edge;
                }
            }

            if (node === (atStart ? endContainer : startContainer))
                break;
            node = atStart ? nodes.nextNode() : nodes.previousNode();
        }

        return null;
    }

    #characterEdge(part, node, from, to, atStart)
    {
        const isLowSurrogate = i => i > from && i < to && node.data.charCodeAt(i) >> 10 === 0x37;

        for (let i = atStart ? from : to - 1; i >= from && i < to; i += atStart ? 1 : -1) {
            if (isLowSurrogate(i))
                continue;

            part.setStart(node, i);
            part.setEnd(node, isLowSurrogate(i + 1) ? i + 2 : i + 1);

            const rects = part.getClientRects();
            const rect = rects[atStart ? 0 : rects.length - 1];

            if (!rect?.height || !rect.width)
                continue;

            const element = EphyTextSelection.#elementOf(node);
            const rtl = EphyTextSelection.#isRtl(part.toString(), element);

            return { x: atStart === rtl ? rect.right : rect.left, y: rect.top, height: rect.height, rtl, element };
        }

        return null;
    }

    // ---- Fields
    //
    // A script cannot ask for the place of a character in a field, but for the character at a place. So
    // look for the places where the answer changes: the middles of the characters.

    static #firstFrom(low, high, test)
    {
        if (!test(high))
            return null;

        while (high - low > 0.25) {
            const middle = (low + high) / 2;

            if (test(middle))
                high = middle;
            else
                low = middle;
        }

        return high;
    }

    // A scroll bar lies on the field, and there are no characters under it.
    #textRight(field, right, y)
    {
        for (let x = right; x > right - EphyTextSelection.#MAX_SCROLL_BAR_WIDTH; x -= 4) {
            if (this.#positionAt({ x, y })?.offsetNode === field)
                return x;
        }

        return right;
    }

    #fieldEdge(field, offset, atStart)
    {
        const rect = field.getBoundingClientRect();
        const style = getComputedStyle(field);
        const view = this.#clip(field);
        const left = Math.max(rect.left + field.clientLeft + 1, 0);
        const right = this.#textRight(field, Math.min(rect.left + field.clientLeft + field.clientWidth, document.documentElement.clientWidth) - 1,
                                      (Math.max(rect.top, view.top) + Math.min(rect.bottom, view.bottom)) / 2);
        const index = atStart ? offset : offset - 1;
        const height = this.#characterHeight(style);
        const leading = Math.max((parseFloat(style.lineHeight) || height) - height, 0);
        const offsetAt = (x, y) => {
            const position = this.#positionAt({ x, y });

            return position?.offsetNode === field ? position.offset : null;
        };
        let y = (Math.max(rect.top, view.top) + Math.min(rect.bottom, view.bottom)) / 2;
        const hidden = { x: rect.left, y: rect.top, height, rtl: false, hidden: true };

        if (field.localName === 'textarea') {
            // The last line that does not start after the character
            const top = Math.max(rect.top + field.clientTop, view.top) + 1;
            const bottom = Math.min(rect.top + field.clientTop + field.clientHeight, view.bottom) - 1;
            const isRtl = style.direction === 'rtl';
            const lineStart = lineY => offsetAt(isRtl ? right : left, lineY);

            if (bottom <= top || lineStart(top) === null || lineStart(top) > index)
                return hidden;

            const next = EphyTextSelection.#firstFrom(top, bottom, lineY => (lineStart(lineY) ?? Infinity) > index) ?? bottom;
            const first = lineStart(next - 1);
            const begin = lineStart(top) >= first ? top : EphyTextSelection.#firstFrom(top, next, lineY => lineStart(lineY) >= first);

            // The answer changes where the characters of a line end. A line at the edge of the field may be cut off.
            if (next < bottom)
                y = next - height / 2;
            else if (begin > top)
                y = begin + leading + height / 2;
            else
                y = top + parseFloat(style.paddingTop) - field.scrollTop + (leading + height) / 2;
            y = Math.min(Math.max(y, top), bottom);
        }

        if (right <= left)
            return hidden;

        const atLeft = offsetAt(left, y);
        const atRight = offsetAt(right, y);

        if (atLeft === null || atRight === null)
            return hidden;

        const rtl = atLeft > atRight;
        // The middle of the character next to the edge, inside of the selection
        const middle = rtl
            ? EphyTextSelection.#firstFrom(left, right, x => offsetAt(x, y) <= index)
            : EphyTextSelection.#firstFrom(left, right, x => offsetAt(x, y) > index);

        if (middle === null || (rtl ? atLeft <= index : atLeft > index))
            return hidden;

        const half = this.#characterWidth(field, style, index) / 2;

        return { x: middle + (atStart === rtl ? half : -half), y: y - height / 2, height, rtl, element: field };
    }

    #measure(style, text)
    {
        // Not in the document, so the page does not see it.
        this.#canvas ??= document.createElement('canvas').getContext('2d');
        this.#canvas.font = style.font;

        return this.#canvas.measureText(text);
    }

    #characterHeight(style)
    {
        const { fontBoundingBoxAscent, fontBoundingBoxDescent } = this.#measure(style, 'x');

        return fontBoundingBoxAscent + fontBoundingBoxDescent;
    }

    #characterWidth(field, style, index)
    {
        const character = field.type === 'password' ? '•' : String.fromCodePoint(field.value.codePointAt(index) ?? 0x20);

        return this.#measure(style, character).width + (parseFloat(style.letterSpacing) || 0);
    }

    // ---- Changing it

    #positionAt({ x, y })
    {
        return document.caretPositionFromPoint(x, y, { shadowRoots: this.#shadowRoots });
    }

    static #isSelectable(element)
    {
        // Without the prefix, WebKit does not know this property: such a text can be selected with a mouse too.
        return getComputedStyle(element).webkitUserSelect !== 'none';
    }

    holdWord(point)
    {
        const element = EphyTextSelection.#elementAt(document, point);

        if (!element || this.#touchHandled)
            return false;

        for (let node = element; node; node = EphyTextSelection.#parentOf(node)) {
            if (node.matches(EphyTextSelection.#PRESSABLE))
                return false;
        }

        this.#shadowRoots = [];
        for (let root = element.getRootNode(); root instanceof ShadowRoot; root = root.host.getRootNode())
            this.#shadowRoots.push(root);

        const position = this.#positionAt(point);
        const word = EphyTextSelection.#isField(element)
            ? this.#wordInField(element, position)
            : this.#wordInText(position, point);

        if (!word)
            return false;

        const other = this.#page()?.active;

        if (other !== this)
            other?.clear();

        this.#hasTouch = true;
        this.#select(word[0], word[1]);
        this.#drag = { word, moving: word[1], line: null, point: null, scrolling: false };
        this.#update();
        // The page must not be pulled down with the finger that selects.
        window.top.ephyPullRefresh?.refuse();

        return true;
    }

    #wordInField(field, position)
    {
        if (position?.offsetNode !== field || !field.value.trim())
            return null;

        const segments = new Intl.Segmenter(undefined, { granularity: 'word' }).segment(field.value);
        const before = position.offset > 0 ? segments.containing(position.offset - 1) : null;
        const after = segments.containing(position.offset);
        const word = [after, before].find(segment => segment?.isWordLike) ?? after ?? before;

        if (!word?.segment.trim())
            return null;

        // Dots, one for each character, are no words.
        if (field.type === 'password')
            return [{ node: field, offset: 0 }, { node: field, offset: field.value.length }];

        return [{ node: field, offset: word.index }, { node: field, offset: word.index + word.segment.length }];
    }

    #wordInText(position, { x, y })
    {
        const node = position?.offsetNode;

        if (node?.nodeType !== Node.TEXT_NODE || !EphyTextSelection.#isSelectable(EphyTextSelection.#elementOf(node)))
            return null;

        // The nearest text may be far away. It has to be the one under the finger.
        const range = document.createRange();
        const isHit = (offset, slack) => {
            if (offset < 0 || offset >= node.length)
                return false;

            range.setStart(node, offset);
            range.setEnd(node, offset + 1);

            return Array.from(range.getClientRects()).some(rect =>
                x >= rect.left - slack && x <= rect.right + slack && y >= rect.top - 4 && y <= rect.bottom + 4);
        };
        const near = [position.offset, position.offset - 1];
        const offset = near.find(offset => isHit(offset, 0)) ?? near.find(offset => isHit(offset, 2));

        if (offset === undefined)
            return null;

        range.setStart(node, offset);
        range.collapse(true);
        range.expand('word');

        if (!range.toString().trim())
            return null;

        return [{ node: range.startContainer, offset: range.startOffset }, { node: range.endContainer, offset: range.endOffset }];
    }

    #select(anchor, focus)
    {
        const field = anchor.node;

        if (EphyTextSelection.#isField(field)) {
            const [start, end] = [anchor.offset, focus.offset].sort((a, b) => a - b);

            field.focus({ preventScroll: true });
            field.setSelectionRange(start, end, anchor.offset > focus.offset ? 'backward' : 'forward');
            return;
        }

        if (EphyTextSelection.#isField(document.activeElement))
            document.activeElement.blur();
        getSelection().setBaseAndExtent(anchor.node, anchor.offset, focus.node, focus.offset);
    }

    // Negative when a is before b
    static #compare(a, b)
    {
        if (a.node === b.node)
            return a.offset - b.offset;

        const range = document.createRange();

        range.setStart(b.node, b.offset);

        try {
            return range.comparePoint(a.node, a.offset);
        } catch {
            // Not in the same tree
            return NaN;
        }
    }

    #isAtStart(selection)
    {
        const { node, offset } = this.#drag.moving;

        return selection.field ? offset === selection.start : node === selection.range.startContainer && offset === selection.range.startOffset;
    }

    beginDragHere(end)
    {
        const selection = this.#current();

        if (!selection)
            return false;

        const { field, start, end: fieldEnd, range } = selection;
        const ends = field
            ? [{ node: field, offset: start }, { node: field, offset: fieldEnd }]
            : [{ node: range.startContainer, offset: range.startOffset }, { node: range.endContainer, offset: range.endOffset }];

        if (end === 'start')
            ends.reverse();

        // Everything but the word of a long press starts with nothing: just the end that stays.
        this.#drag = { word: [ends[0], ends[0]], moving: ends[1], line: null, point: null, scrolling: false };

        return true;
    }

    endDragHere()
    {
        this.#drag = null;
        this.schedule();
    }

    dragHere(point)
    {
        if (!this.#drag)
            return;

        this.#drag.point = point;
        this.#moveEnd(point);

        if (!this.#drag.scrolling) {
            this.#drag.scrolling = true;
            requestAnimationFrame(() => this.#scrollAtEdge());
        }
    }

    // What is stuck to an edge covers the text there.
    #uncovered(clip)
    {
        const x = (clip.left + clip.right) / 2;
        const result = { ...clip };
        const element = EphyTextSelection.#elementOf(this.#drag.word[0].node);
        const stuck = y => EphyTextSelection.#stuckAt({ x, y }, element)?.getBoundingClientRect();
        const middle = (clip.top + clip.bottom) / 2;
        const top = stuck(clip.top + 1);
        const bottom = stuck(clip.bottom - 1);

        if (top && top.bottom < middle)
            result.top = top.bottom;
        if (bottom && bottom.top > middle)
            result.bottom = bottom.top;

        return result;
    }

    // What the end that stays is in: the innermost part that can scroll towards the finger, or the page.
    // The other end remains in there until it is scrolled through.
    #scrollArea()
    {
        const { word, point } = this.#drag;
        const step = (position, low, high) => {
            // In a small field the zones would meet.
            const size = Math.min(EphyTextSelection.#SCROLL_ZONE, (high - low) / 4);
            const past = position < low + size ? position - low - size : position > high - size ? position - high + size : 0;

            return Math.sign(past) * Math.min(Math.ceil(Math.abs(past) / 4), EphyTextSelection.#MAX_SCROLL_STEP);
        };
        const canMove = (position, size, view, delta) => delta < 0 ? position > 0 : delta > 0 && position + view < size - 1;

        for (let node = EphyTextSelection.#elementOf(word[0].node); node; node = EphyTextSelection.#parentOf(node)) {
            const isField = EphyTextSelection.#isField(node);
            const isPage = node === document.scrollingElement;
            const { overflowY } = getComputedStyle(node);

            if (!isPage && (node === document.body || (!isField && !['auto', 'scroll'].includes(overflowY))))
                continue;

            const clip = isPage ? this.#uncovered(this.#clip(null)) : this.#clip(node);
            const dx = isField ? step(point.x, clip.left, clip.right) : 0;
            const dy = step(point.y, clip.top, clip.bottom);

            if (canMove(node.scrollTop, node.scrollHeight, node.clientHeight, dy) ||
                canMove(node.scrollLeft, node.scrollWidth, node.clientWidth, dx))
                return { node, clip, dx, dy };
            // A selection does not leave a field.
            if (isField)
                return { node, clip, dx: 0, dy: 0 };
        }

        return { node: document.scrollingElement, clip: this.#uncovered(this.#clip(null)), dx: 0, dy: 0 };
    }

    #moveEnd({ x, y })
    {
        const drag = this.#drag;
        const field = EphyTextSelection.#isField(drag.word[0].node) ? drag.word[0].node : null;
        const { clip } = this.#scrollArea();
        const right = field ? this.#textRight(field, clip.right - 1, (clip.top + clip.bottom) / 2) : clip.right - 1;

        // Below its only line, a field says that the end is meant.
        if (field?.localName === 'input')
            y = (clip.top + clip.bottom) / 2;
        const inside = {
            x: Math.min(Math.max(x, clip.left + 1), right),
            y: Math.min(Math.max(y, clip.top + 1), clip.bottom - 1),
        };

        // Leave a line only when the finger is well past its edge, so that the end does not go back and forth.
        if (drag.line) {
            const slack = (drag.line.bottom - drag.line.top) / 4;

            if (inside.y >= drag.line.top - slack && inside.y <= drag.line.bottom + slack)
                inside.y = Math.min(Math.max(inside.y, drag.line.top + 1), drag.line.bottom - 1);
        }

        const position = this.#positionAt(inside);

        if (!position?.offsetNode)
            return;

        const moving = { node: position.offsetNode, offset: position.offset };

        if (field ? moving.node !== field : !this.#canEndAt(moving))
            return;

        const [first, last] = drag.word;
        const toFirst = EphyTextSelection.#compare(moving, first);
        const toLast = EphyTextSelection.#compare(moving, last);

        if (Number.isNaN(toFirst) || Number.isNaN(toLast))
            return;

        if (toFirst < 0) {
            drag.moving = moving;
            this.#select(last, moving);
        } else if (toLast > 0) {
            drag.moving = moving;
            this.#select(first, moving);
        } else if (first !== last) {
            // Back in the word that was held
            drag.moving = last;
            this.#select(first, last);
        }
        // Otherwise nothing would be left: keep what there is.

        const selection = this.#current();

        if (!selection)
            return;

        const edge = this.#edges(selection)[this.#isAtStart(selection) ? 0 : 1];

        drag.line = edge?.visible ? { top: edge.y, bottom: edge.y + edge.height } : null;
        this.#update();
    }

    #canEndAt({ node })
    {
        const element = EphyTextSelection.#elementOf(node);
        const start = EphyTextSelection.#elementOf(this.#drag.word[0].node);
        const host = editable => {
            while (editable.parentElement?.isContentEditable)
                editable = editable.parentElement;

            return editable.isContentEditable ? editable : null;
        };

        return !EphyTextSelection.#isField(node) && EphyTextSelection.#isSelectable(element) && host(element) === host(start);
    }

    #scrollAtEdge()
    {
        const drag = this.#drag;

        if (!drag)
            return;

        const { node, dx, dy } = this.#scrollArea();

        drag.scrolling = Boolean(dx || dy);
        if (!drag.scrolling)
            return;

        node.scrollBy({ left: dx, top: dy, behavior: 'instant' });
        drag.line = null;
        this.#moveEnd(drag.point);
        requestAnimationFrame(() => this.#scrollAtEdge());
    }
};
