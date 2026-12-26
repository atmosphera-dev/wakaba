// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Runs in a JavaScript world of its own, where the page can't see or change it.
// Tells which element is pointed at, where it is, and how the page is scrolled:
// at most once per frame, and only when something changed.
(() => {
    if (Object.hasOwn(globalThis, 'wakaba'))
        return;
    if (window !== window.top) {
        watchFrame();
        return;
    }

    // A form's fields hide its properties of the same name, in this world too. So what is
    // asked of any element is taken from where the page's HTML doesn't reach.
    const getter = (type, name) => {
        const { get } = Object.getOwnPropertyDescriptor(type.prototype, name);
        return object => get.call(object);
    };
    const shadowRoot = getter(Element, 'shadowRoot');
    const isConnected = getter(Node, 'isConnected');
    const nodeType = getter(Node, 'nodeType');
    const parentElement = getter(Node, 'parentElement');
    const ownerDocument = getter(Node, 'ownerDocument');
    const firstChild = getter(Node, 'firstChild');
    const nextSibling = getter(Node, 'nextSibling');
    const children = getter(Element, 'children');
    const localName = getter(Element, 'localName');
    const rectOf = element => Element.prototype.getBoundingClientRect.call(element);

    let pointer = null; // where the mouse is and in which frame, null when it isn't over the page
    let pointerIsNew = false;
    let mouseMoved = false;
    let watched = null;
    let foundByMouse = false; // and not because the page moved under it
    let count = 0;
    let frame = 0;
    let lastReport = '';

    // Pictures and frames whose code is shown. Others are one element of the page.
    let entered = new WeakSet();

    function elementAt({ x, y, view }) {
        let found = view.document.elementFromPoint(x, y);
        for (let root; found && (root = shadowRoot(found));) {
            const inner = root.elementFromPoint(x, y);
            if (!inner || Node.prototype.getRootNode.call(inner) !== root)
                break;
            found = inner;
        }
        if (!found)
            return null;

        let closed = null;
        for (let above = found; above; above = parentElement(above)) {
            if (localName(above) === 'svg' && !entered.has(above))
                closed = above;
        }
        for (const frame of framesAround(found)) {
            if (!entered.has(frame))
                closed = frame;
        }
        return closed ?? found;
    }

    // The same, and also inside the frames whose code is shown.
    function elementInFrames(x, y) {
        const place = { x, y, view: window };
        let found = elementAt(place);
        while (found && localName(found) === 'iframe' && entered.has(found)) {
            const view = found.contentDocument?.defaultView;
            if (!view)
                break;
            const outer = boxOf(view.document.documentElement);
            const root = rectOf(view.document.documentElement);
            const inner = elementAt({ x: x - outer.x + root.x, y: y - outer.y + root.y, view });
            if (!inner)
                break;
            found = inner;
        }
        return found;
    }

    // The <iframe> elements an element is in, from the inside out.
    function framesAround(element) {
        const frames = [];
        for (let view = ownerDocument(element).defaultView; view && view !== window;
             view = view.parent) {
            if (view.frameElement)
                frames.push(view.frameElement);
        }
        return frames;
    }

    // Where an element is in the view of the whole page.
    function boxOf(element) {
        const { x, y, width, height } = rectOf(element);
        const box = { x, y, width, height };
        for (const frame of framesAround(element)) {
            const outer = rectOf(frame);
            const style = getComputedStyle(frame);
            box.x += outer.x + frame.clientLeft + parseFloat(style.paddingLeft);
            box.y += outer.y + frame.clientTop + parseFloat(style.paddingTop);
        }
        return box;
    }

    function watch(element, byMouse) {
        if (element === watched)
            return;
        watched = element;
        foundByMouse = byMouse;
        if (element)
            ++count;
    }

    // How much a color covers what is behind it, from 0 to 1.
    function opacityOf(color) {
        const alpha = color.startsWith('rgba(') || color.includes('/')
            ? /([\d.]+)\s*\)$/.exec(color) : null;
        return alpha ? Number(alpha[1]) : 1;
    }

    // The color the page is painted on: of the frontmost elements that fill the view.
    function paintedBackground() {
        const root = document.documentElement;
        const scheme = getComputedStyle(root).colorScheme;
        const dark = scheme.includes('dark')
            && (!scheme.includes('light') || matchMedia('(prefers-color-scheme: dark)').matches);
        let color = dark ? 'rgb(18, 18, 18)' : 'rgb(255, 255, 255)';
        const fillsView = element => {
            const box = rectOf(element);
            return box.left <= 0 && box.top <= 0 && box.right >= root.clientWidth
                && box.bottom >= innerHeight;
        };
        for (let element = root; element;) {
            const own = getComputedStyle(element).backgroundColor;
            if (opacityOf(own) >= 0.5)
                color = own;
            // The background of <body> fills the view when <html> has none.
            element = element === root && opacityOf(own) === 0 && document.body
                || Array.prototype.find.call(children(element), fillsView);
        }
        return color;
    }

    // Asked for each frame while something is watched, so it is not looked up each time.
    let background = '';
    let backgroundAge = -Infinity;

    function currentBackground() {
        if (document.documentElement && performance.now() - backgroundAge > 500) {
            backgroundAge = performance.now();
            background = paintedBackground();
        }
        return background;
    }

    function hasText(element) {
        for (let node = firstChild(element); node; node = nextSibling(node)) {
            if (nodeType(node) === Node.TEXT_NODE && node.data.trim() !== '')
                return true;
        }
        return false;
    }

    // The element with text, or without anything in it, nearest to the middle of the view.
    function middleElement() {
        const middle = { x: innerWidth / 2, y: innerHeight / 2 };
        const between = (from, value, to) => Math.max(from - value, value - to, 0);
        let element = document.body;
        while (element && !hasText(element) && localName(element) !== 'svg') {
            let nearest = null;
            let least = [Infinity, Infinity];
            for (const child of children(element)) {
                const box = rectOf(child);
                if (box.width === 0 || box.height === 0)
                    continue;
                const distance = [between(box.top, middle.y, box.bottom),
                                  between(box.left, middle.x, box.right)];
                if (distance[0] < least[0]
                    || (distance[0] === least[0] && distance[1] < least[1])) {
                    nearest = child;
                    least = distance;
                }
            }
            if (!nearest)
                break;
            element = nearest;
        }
        return element;
    }

    function report() {
        const box = watched && boxOf(watched);
        const page = document.scrollingElement ?? document.documentElement;
        const text = JSON.stringify({
            element: watched ? count : 0,
            byMouse: foundByMouse,
            box: box ? [box.x, box.y, box.width, box.height] : [0, 0, 0, 0],
            scroll: [scrollX, scrollY],
            view: [innerWidth, innerHeight],
            page: [page?.scrollWidth ?? 0, page?.scrollHeight ?? 0],
            pixelRatio: devicePixelRatio,
            background: currentBackground(),
        });
        if (text === lastReport)
            return;
        lastReport = text;
        wakabaReport(text);
    }

    // Sees the page grow while nothing is pointed at.
    const growth = new ResizeObserver(schedule);
    let watchesGrowth = false;

    function tick() {
        frame = 0;
        if (!watchesGrowth && document.documentElement) {
            watchesGrowth = true;
            growth.observe(document.documentElement);
        }
        if (watched && !(isConnected(watched) && ownerDocument(watched).defaultView)) {
            watched = null;
            pointerIsNew = true;
        }
        // Only after the mouse or the page moved. A value being changed must not make
        // another element slip under a mouse that stands still.
        if (pointer && pointerIsNew)
            watch(elementAt(pointer) ?? watched, mouseMoved);
        pointerIsNew = false;
        mouseMoved = false;
        report();
        // Nothing announces that a box moved, so look at it in each frame.
        if (watched)
            schedule();
    }

    function schedule() {
        frame ||= requestAnimationFrame(tick);
    }

    function pointerMoved(event, view) {
        // The same place again is not the mouse: the page moved under it. See tick().
        if (pointer?.view === view && pointer.x === event.clientX && pointer.y === event.clientY)
            return;
        pointer = { x: event.clientX, y: event.clientY, view };
        pointerIsNew = true;
        mouseMoved = true;
        schedule();
    }

    // The last element stays: the mouse has to leave the page to reach its styles.
    function pointerLeft(view) {
        if (pointer?.view === view)
            pointer = null;
    }

    function scrolled() {
        pointerIsNew = true;
        schedule();
    }

    // The same for the page and for each frame in it. listener() gives the functions above.
    function listen(listener) {
        const options = { capture: true, passive: true };
        const moved = event => {
            if (event.isTrusted)
                listener()?.pointerMoved(event, window);
        };
        addEventListener('pointermove', moved, options);
        // The only one that comes when the mouse enters a frame inside.
        addEventListener('pointerover', moved, options);
        addEventListener('pointerout', event => {
            if (event.isTrusted && !event.relatedTarget)
                listener()?.pointerLeft(window);
        }, options);
        addEventListener('scroll', () => listener()?.scrolled(), options);
    }

    // A frame only passes on what happens in it. Frames of other sites live in another
    // process, or can't be looked into: they stay one element of the page.
    function watchFrame() {
        globalThis.wakaba = null;
        listen(() => {
            try {
                return window.top.wakaba?.listener;
            } catch {
                return null;
            }
        });
    }

    const listener = { pointerMoved, pointerLeft, scrolled };
    listen(() => listener);
    const options = { capture: true, passive: true };
    addEventListener('resize', schedule, options);
    // The page came back from the Back/Forward cache; the other side forgot it.
    addEventListener('pageshow', event => {
        if (event.persisted) {
            lastReport = '';
            schedule();
        }
    }, options);

    globalThis.wakaba = {
        listener,
        // Whether the mouse finds what is inside this picture or frame.
        setEntered(element, isEntered) {
            if (isEntered)
                entered.add(element);
            else
                entered.delete(element);
        },
        leaveAll() {
            entered = new WeakSet();
        },
        middle: middleElement,
        at: elementInFrames,
        // How much of an element, from 0 to 1, is above the middle of the view.
        partAboveMiddle(element) {
            const box = rectOf(element);
            return Math.min(1, Math.max(0, (innerHeight / 2 - box.top) / (box.height || 1)));
        },
        // The element with this number, as long as it is the pointed one.
        element: number => (number === count ? watched : null),
        // Points at a node without the mouse.
        watch(node) {
            pointer = null;
            watch(nodeType(node) === Node.ELEMENT_NODE
                ? node
                : parentElement(node) ?? Node.prototype.getRootNode.call(node).host ?? null, false);
            schedule();
        },
    };
    schedule();
})();
