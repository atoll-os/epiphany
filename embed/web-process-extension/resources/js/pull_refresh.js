'use strict';

/* Reports whether pulling the page down may reload it: where the page is ("top" or "scrolled"),
 * and for each touch whether the page leaves the drag to the browser ("yes" or "no").
 *
 * The browser asks for both, so whatever is in doubt here is a "no". */
var EphyPullRefresh = class EphyPullRefresh {
    // A page that has just arrived at its top is often still being flicked there.
    static #REST_TIME = 300;

    #report;
    #restId = 0;
    // The answer for the touch that is on the page now. A "no" is final.
    #touchAnswer = null;

    // What the page did with the last drag on an element: true when it left it to the browser.
    #answers = new WeakMap();

    constructor(report)
    {
        this.#report = report;

        const options = { capture: true, passive: true };

        if (window !== window.top) {
            // The page around it is not told about a touch in here.
            window.addEventListener('touchstart', () => this.#report('no'), options);
            return;
        }

        window.addEventListener('touchstart', event => this.#handleTouchStart(event), options);
        window.addEventListener('touchmove', event => this.#handleTouchMove(event), options);
        window.addEventListener('scroll', event => {
            if (event.target === document)
                this.#reportPosition();
        }, options);
        window.addEventListener('DOMContentLoaded', () => this.#reportPosition());
        window.addEventListener('pageshow', () => this.#reportPosition());
    }

    #isAtTop()
    {
        const scroller = document.scrollingElement ?? document.documentElement;
        return scroller !== null && scroller.scrollTop <= 0;
    }

    #reportPosition()
    {
        clearTimeout(this.#restId);

        if (this.#isAtTop())
            this.#restId = setTimeout(() => this.#report('top'), EphyPullRefresh.#REST_TIME);
        else
            this.#report('scrolled');
    }

    #reportTouch(answer)
    {
        if (this.#touchAnswer === 'no' || this.#touchAnswer === answer)
            return;

        this.#touchAnswer = answer;
        this.#report(answer);
    }

    #handleTouchStart(event)
    {
        if (event.touches.length === 1)
            this.#touchAnswer = null;

        if (event.touches.length > 1 || !this.#leavesDragToBrowser(event.composedPath())) {
            this.#reportTouch('no');
            return;
        }

        this.#whenHandled(event, target => {
            // A fast pull takes the touch from the page before it was asked about a move.
            if (event.defaultPrevented)
                this.#reportTouch('no');
            else if (this.#answers.get(target))
                this.#reportTouch('yes');
        });
    }

    #handleTouchMove(event)
    {
        this.#whenHandled(event, target => {
            const answer = !event.defaultPrevented;

            this.#answers.set(target, answer);
            this.#reportTouch(answer ? 'yes' : 'no');
        });
    }

    // The page's own listeners run after the one here.
    #whenHandled(event, callback)
    {
        const target = event.composedPath()[0];

        setTimeout(() => callback(target), 0);
    }

    #leavesDragToBrowser(path)
    {
        if (document.fullscreenElement || window.visualViewport?.scale > 1.01)
            return false;

        return path.every(node => !(node instanceof Element) || this.#elementLeavesDrag(node));
    }

    #elementLeavesDrag(element)
    {
        if (this.#answers.get(element) === false || element.localName === 'canvas' || element.scrollTop > 0)
            return false;

        const style = getComputedStyle(element);

        if (['contain', 'none'].includes(style.overscrollBehaviorY))
            return false;

        if (!/auto|manipulation|pan-y|pan-down/.test(style.touchAction ?? 'auto'))
            return false;

        return element === document.scrollingElement || !this.#isScroller(element, style);
    }

    #isScroller(element, style)
    {
        // The overflow of the body is that of the page, unless the root has its own.
        if (element === document.body && getComputedStyle(document.documentElement).overflowY === 'visible')
            return false;

        return ['auto', 'scroll'].includes(style.overflowY) && element.scrollHeight > element.clientHeight;
    }
};
