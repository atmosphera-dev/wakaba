// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Runs in a JavaScript world of its own, where the page can't see or change it.
// Tells which element is pointed at, where it is, and how the page is scrolled:
// at most once per frame, and only when something changed.
(() => {
    // Frames inside the page count as one element of it.
    if (window !== window.top || Object.hasOwn(globalThis, 'wakaba'))
        return;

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

    let pointer = null; // where the mouse is, null when it isn't over the page
    let pointerIsNew = false;
    let watched = null;
    let count = 0;
    let frame = 0;
    let lastReport = '';

    function elementAt({ x, y }) {
        let found = document.elementFromPoint(x, y);
        for (let root; found && (root = shadowRoot(found));) {
            const inner = root.elementFromPoint(x, y);
            if (!inner || Node.prototype.getRootNode.call(inner) !== root)
                break;
            found = inner;
        }
        return found;
    }

    function watch(element) {
        if (element === watched)
            return;
        watched = element;
        if (element)
            ++count;
    }

    function report() {
        const box = watched && Element.prototype.getBoundingClientRect.call(watched);
        const page = document.scrollingElement ?? document.documentElement;
        const text = JSON.stringify({
            element: watched ? count : 0,
            box: box ? [box.x, box.y, box.width, box.height] : [0, 0, 0, 0],
            scroll: [scrollX, scrollY],
            view: [innerWidth, innerHeight],
            page: [page?.scrollWidth ?? 0, page?.scrollHeight ?? 0],
            pixelRatio: devicePixelRatio,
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
        if (watched && !isConnected(watched)) {
            watched = null;
            pointerIsNew = true;
        }
        // Only after the mouse or the page moved. A value being changed must not make
        // another element slip under a mouse that stands still.
        if (pointer && pointerIsNew)
            watch(elementAt(pointer) ?? watched);
        pointerIsNew = false;
        report();
        // Nothing announces that a box moved, so look at it in each frame.
        if (watched)
            schedule();
    }

    function schedule() {
        frame ||= requestAnimationFrame(tick);
    }

    function pointerMoved(event) {
        // The same place again is not the mouse: the page moved under it. See tick().
        if (!event.isTrusted || (pointer?.x === event.clientX && pointer.y === event.clientY))
            return;
        pointer = { x: event.clientX, y: event.clientY };
        pointerIsNew = true;
        schedule();
    }

    const options = { capture: true, passive: true };
    addEventListener('pointermove', pointerMoved, options);
    // The only one that comes when the mouse enters a frame inside the page.
    addEventListener('pointerover', pointerMoved, options);
    // The last element stays: the mouse has to leave the page to reach its styles.
    addEventListener('pointerout', event => {
        if (event.isTrusted && !event.relatedTarget)
            pointer = null;
    }, options);
    addEventListener('scroll', () => {
        pointerIsNew = true;
        schedule();
    }, options);
    addEventListener('resize', schedule, options);
    // The page came back from the Back/Forward cache; the other side forgot it.
    addEventListener('pageshow', event => {
        if (event.persisted) {
            lastReport = '';
            schedule();
        }
    }, options);

    globalThis.wakaba = {
        // The element with this number, as long as it is the pointed one.
        element: number => (number === count ? watched : null),
        // Points at a node without the mouse.
        watch(node) {
            pointer = null;
            watch(nodeType(node) === Node.ELEMENT_NODE
                ? node
                : parentElement(node) ?? Node.prototype.getRootNode.call(node).host ?? null);
            schedule();
        },
    };
    schedule();
})();
