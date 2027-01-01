// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Runs in a JavaScript world of its own, where the page can't see or change it.
// Tells which element is pointed at, where it is, and how the page is scrolled:
// at most once per frame, and only when something changed.
//
// settleAfter: for how many milliseconds the mouse has to stay on something else before that
// is what it points at.
(settleAfter => {
    if (Object.hasOwn(globalThis, 'wakaba'))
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
    const ownerDocument = getter(Node, 'ownerDocument');
    const firstChild = getter(Node, 'firstChild');
    const nextSibling = getter(Node, 'nextSibling');
    const children = getter(Element, 'children');
    const localName = getter(Element, 'localName');
    const namespaceURI = getter(Element, 'namespaceURI');
    const assignedSlot = getter(Element, 'assignedSlot');
    const clientLeft = getter(Element, 'clientLeft');
    const clientTop = getter(Element, 'clientTop');
    const clientWidth = getter(Element, 'clientWidth');
    const clientHeight = getter(Element, 'clientHeight');
    const offsetWidth = getter(HTMLElement, 'offsetWidth');
    const offsetHeight = getter(HTMLElement, 'offsetHeight');
    const documentElement = getter(Document, 'documentElement');
    const bodyOf = getter(Document, 'body');
    const scrollingElement = getter(Document, 'scrollingElement');
    const defaultView = getter(Document, 'defaultView');
    const contentDocument = getter(HTMLIFrameElement, 'contentDocument');
    const scrollWidth = getter(Element, 'scrollWidth');
    const scrollHeight = getter(Element, 'scrollHeight');
    const shadowHost = getter(ShadowRoot, 'host');
    const rootOf = node => Node.prototype.getRootNode.call(node);
    const rectOf = element => Element.prototype.getBoundingClientRect.call(element);

    function hostOf(root) {
        if (nodeType(root) !== Node.DOCUMENT_FRAGMENT_NODE)
            return null;
        try {
            return shadowHost(root);
        } catch {
            // An ordinary DocumentFragment has no host.
            return null;
        }
    }

    if (window !== window.top) {
        watchFrame();
        return;
    }

    // Where the mouse is and in which frame. Null when it isn't over the page, or when the
    // other side has pointed at something since.
    let pointer = null;
    let pointerIsNew = false;
    let place = null; // where the mouse is on the screen, also when that doesn't count
    let mouseMoved = false;
    let watched = null;
    // What the mouse is on now, as long as it hasn't stayed there: the element, since when,
    // whether the mouse moved there, and when it did.
    let next = null;
    let isPlaceUnknown = false; // although the element is there to be seen
    let foundByMouse = false; // and not because the page moved under it
    let count = 0;
    // The mouse and the other side take different ways to here, so what happened first can
    // arrive last. What counts is when it happened, in milliseconds of this page's clock.
    let newest = 0;
    let pointedAt = 0; // the same for the watched element
    let passedBy = 0; // see passBy()
    let menuPlace = null; // where a menu was asked for last, and the element there
    let frame = 0;
    let lastReport = '';

    // Pictures and frames whose code is shown. Others are one element of the page.
    let entered = new WeakSet();

    // Whether an element reaches further than its box, to be clicked there: sites stretch an
    // empty ::before or ::after of a link over a whole card.
    function isStretched(element) {
        return ['::before', '::after'].some(part => {
            const style = getComputedStyle(element, part);
            return style.content !== 'none' && ['absolute', 'fixed'].includes(style.position)
                && opacityOf(style.backgroundColor) < 0.5 && style.backgroundImage === 'none';
        });
    }

    // Whether an element that the mouse finds at a place in the view of its frame lies there
    // without being seen.
    function isOnlyForTheMouse(element, x, y) {
        const rects = Array.from(Element.prototype.getClientRects.call(element));
        if (rects.length > 0 && !isPainted(element, { visibilityProperty: true }))
            return true;
        return isStretched(element) && !rects.some(rect =>
            x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom);
    }

    // What the mouse points at in a document or shadow root: what is in front, unless that
    // isn't seen there and something behind it is.
    function frontmost(root, x, y) {
        const all = elementsAt(root, x, y).filter(element => rootOf(element) === root);
        if (all.length === 0 || !isOnlyForTheMouse(all[0], x, y))
            return all[0] ?? null;
        return all.find(element => !isInside(all[0], element) && !isOnlyForTheMouse(element, x, y))
            ?? all[0];
    }

    function elementAt({ x, y, view }) {
        let found = frontmost(view.document, x, y);
        for (let root; found && (root = shadowRoot(found));) {
            const inner = frontmost(root, x, y);
            if (!inner)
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
            const doc = contentDocument(found);
            const view = doc && defaultView(doc);
            if (!view)
                break;
            const innerPlace = placeInFrame({ x, y }, found);
            const inner = elementAt({ ...innerPlace, view });
            if (!inner)
                break;
            found = inner;
        }
        return found;
    }

    // The <iframe> elements an element is in, from the inside out.
    function framesAround(element) {
        const frames = [];
        for (let view = defaultView(ownerDocument(element)); view && view !== window;
             view = view.parent) {
            if (view.frameElement)
                frames.push(view.frameElement);
        }
        return frames;
    }

    // The affine mapping from a frame's content coordinates to its containing view.
    // Translation (including transform origins and layout) comes from the actual box;
    // the linear part includes the frame and its transformed ancestors.
    function frameMapping(frame) {
        const outer = rectOf(frame);
        const style = getComputedStyle(frame);
        let linear = new DOMMatrix();
        for (let above = frame; above; above = around(above)) {
            const own = getComputedStyle(above);
            let matrix = new DOMMatrix(own.transform === 'none' ? undefined : own.transform);
            if (own.scale !== 'none') {
                const values = own.scale.split(' ').map(Number);
                matrix = new DOMMatrix().scale(values[0], values[1] ?? values[0]).multiply(matrix);
            }
            if (own.rotate !== 'none') {
                const angle = parseFloat(own.rotate);
                const degrees = own.rotate.endsWith('rad') ? angle * 180 / Math.PI
                    : own.rotate.endsWith('turn') ? angle * 360 : angle;
                matrix = new DOMMatrix().rotate(degrees).multiply(matrix);
            }
            matrix = new DOMMatrix().scale(Number(own.zoom) || 1).multiply(matrix);
            linear = matrix.multiply(linear);
        }
        const { a, b, c, d } = linear;
        const width = offsetWidth(frame), height = offsetHeight(frame);
        const left = Math.min(0, a * width, c * height, a * width + c * height);
        const top = Math.min(0, b * width, d * height, b * width + d * height);
        return new DOMMatrix([a, b, c, d, outer.x - left, outer.y - top])
            .translate(clientLeft(frame) + parseFloat(style.paddingLeft),
                       clientTop(frame) + parseFloat(style.paddingTop));
    }

    function outOfFrame({ x, y, width, height }, frame) {
        const mapping = frameMapping(frame);
        const corners = [[x, y], [x + width, y], [x, y + height], [x + width, y + height]]
            .map(([x, y]) => mapping.transformPoint({ x, y }));
        const left = Math.min(...corners.map(point => point.x));
        const top = Math.min(...corners.map(point => point.y));
        return {
            x: left, y: top,
            width: Math.max(...corners.map(point => point.x)) - left,
            height: Math.max(...corners.map(point => point.y)) - top,
        };
    }

    function placeInFrame(point, frame) {
        for (const outer of [...framesAround(frame)].reverse().concat(frame))
            point = frameMapping(outer).inverse().transformPoint(point);
        return { x: point.x, y: point.y };
    }

    // Where an element is in the view of the whole page.
    function boxOf(element) {
        const { x, y, width, height } = rectOf(element);
        return framesAround(element).reduce(outOfFrame, { x, y, width, height });
    }

    // The element around another one as the page is drawn, also out of a shadow root.
    function around(element) {
        return assignedSlot(element) ?? parentElement(element) ?? hostOf(rootOf(element));
    }

    function isInside(element, outer) {
        for (let above = element; above; above = around(above)) {
            if (above === outer)
                return true;
        }
        return false;
    }

    const isEmpty = box => !(box.width > 0 && box.height > 0);

    function intersection(a, b) {
        const x = Math.max(a.x, b.x);
        const y = Math.max(a.y, b.y);
        return {
            x, y,
            width: Math.min(a.x + a.width, b.x + b.width) - x,
            height: Math.min(a.y + a.height, b.y + b.height) - y,
        };
    }

    function union(a, b) {
        const x = Math.min(a.x, b.x);
        const y = Math.min(a.y, b.y);
        return {
            x, y,
            width: Math.max(a.x + a.width, b.x + b.width) - x,
            height: Math.max(a.y + a.height, b.y + b.height) - y,
        };
    }

    // Whether an element has a box and is not transparent, and neither is anything around it.
    function isPainted(element, more = {}) {
        return Element.prototype.checkVisibility.call(element, {
            opacityProperty: true, contentVisibilityAuto: true, ...more,
        });
    }

    // Everything at a place in the view of a document or shadow root, the frontmost first.
    function elementsAt(root, x, y) {
        const type = nodeType(root) === Node.DOCUMENT_NODE ? Document : ShadowRoot;
        return type.prototype.elementsFromPoint.call(root, x, y);
    }

    // Whether an element with this position is placed inside one around it, and so is also
    // cut off by it.
    function isPlacedIn(style, position) {
        if (position !== 'absolute' && position !== 'fixed')
            return true;
        return position === 'absolute' && style.position !== 'static'
            || [style.transform, style.translate, style.rotate, style.scale, style.perspective,
                style.filter, style.backdropFilter].some(value => value !== 'none')
            || /paint|layout|strict|content/.test(style.contain)
            || /transform|translate|rotate|scale|perspective|filter/.test(style.willChange);
    }

    // The part of an element's own box where things in it can be seen. Unlimited in a
    // direction in which it cuts nothing off.
    function openingOf(element, style) {
        const box = rectOf(element);
        const opening = { x: -1e6, y: -1e6, width: 2e6, height: 2e6 };
        if (style.display === 'inline' || style.display === 'contents')
            return opening;
        const isHtml = namespaceURI(element) === 'http://www.w3.org/1999/xhtml';
        // The page may show it larger or smaller than it is.
        const scaleX = isHtml && offsetWidth(element) ? box.width / offsetWidth(element) : 1;
        const scaleY = isHtml && offsetHeight(element) ? box.height / offsetHeight(element) : 1;
        if (style.overflowX !== 'visible') {
            opening.x = box.x + clientLeft(element) * scaleX;
            opening.width = isHtml ? clientWidth(element) * scaleX : box.width;
        }
        if (style.overflowY !== 'visible') {
            opening.y = box.y + clientTop(element) * scaleY;
            opening.height = isHtml ? clientHeight(element) * scaleY : box.height;
        }
        return opening;
    }

    // What the elements around leave of the box of an element, in the view of its frame.
    function cutOff(box, element) {
        const root = documentElement(ownerDocument(element));
        let { position } = getComputedStyle(element);
        for (let above = around(element); above && above !== root; above = around(above)) {
            const style = getComputedStyle(above);
            if (!isPlacedIn(style, position))
                continue;
            position = style.position;
            // What <body> cuts off is cut off by the whole view, unless <html> does that.
            const isForView = parentElement(above) === root
                && getComputedStyle(root).overflowX === 'visible';
            if (!isForView)
                box = intersection(box, openingOf(above, style));
        }
        return box;
    }

    // How much an element covers what is behind it, from 0 to 1. Its text doesn't count.
    function coverOf(element) {
        const solid = ['img', 'video', 'canvas', 'iframe', 'embed', 'object'];
        let cover = solid.includes(localName(element))
            ? 1 : opacityOf(getComputedStyle(element).backgroundColor);
        for (let above = element; above && cover > 0; above = around(above))
            cover *= Number(getComputedStyle(above).opacity);
        return cover;
    }

    // Whether an element can be seen at a place in the view of its frame: 'seen', 'covered',
    // or 'missing' when the mouse wouldn't find it there at all.
    function findAt(element, x, y) {
        const root = rootOf(element);
        let covered = false;
        for (const found of elementsAt(root, x, y)) {
            if (isInside(found, element)) {
                if (covered)
                    return 'covered';
                const host = hostOf(root);
                return host ? findAt(host, x, y) : 'seen';
            }
            covered ||= coverOf(found) > 0.9 && !isOnlyForTheMouse(found, x, y);
        }
        return 'missing';
    }

    // Whether something else lies over all of this part of an element.
    function isCovered(element, part) {
        const rects = Array.from(Element.prototype.getClientRects.call(element))
            .map(rect => intersection(rect, part)).filter(rect => !isEmpty(rect)).slice(0, 6);
        const places = rects.map(rect => [rect.x + rect.width / 2, rect.y + rect.height / 2]);
        for (const [across, down] of [[0.1, 0.1], [0.9, 0.1], [0.1, 0.9], [0.9, 0.9]])
            places.push([part.x + part.width * across, part.y + part.height * down]);
        let covered = false;
        for (const [x, y] of places) {
            const found = findAt(element, x, y);
            if (found === 'seen')
                return false;
            covered ||= found === 'covered';
        }
        if (covered)
            return true;
        // The mouse doesn't find what is cut out by a shape, but also not what lets it through.
        return getComputedStyle(element).pointerEvents !== 'none' && hasShape(element);
    }

    function hasShape(element) {
        for (let above = element; above; above = around(above)) {
            const { clip, clipPath } = getComputedStyle(above);
            if (clip !== 'auto' || clipPath !== 'none')
                return true;
        }
        return false;
    }

    // The part of an element's own box that can be seen, in the view of the whole page. Null
    // when it isn't painted, the elements around it cut all of it off, or something else
    // covers it. What only the whole view cuts off still belongs to the part, unless that is
    // all of it.
    function seenPartOfBox(element) {
        let part = rectOf(element);
        let inner = element;
        for (const frame of [...framesAround(element), null]) {
            if (!isPainted(inner, { visibilityProperty: true }))
                return null;
            part = cutOff(part, inner);
            const { innerWidth: width, innerHeight: height } = defaultView(ownerDocument(inner));
            const inView = intersection(part, { x: 0, y: 0, width, height });
            if (isEmpty(inView) || isCovered(inner, inView))
                return null;
            if (frame)
                part = outOfFrame(inView, frame);
            inner = frame;
        }
        const { x, y, width, height } = part;
        return { x, y, width, height };
    }

    // The part of an element that can be seen, in the view of the whole page, or null. When
    // its own box can't be, that is where the elements in it are: some have no box, or none
    // with a size, and what is in a hidden one can be visible.
    function seenPart(element) {
        // So that a large menu that is closed doesn't take long.
        let left = 60;
        const find = element => {
            const part = seenPartOfBox(element);
            const isContents = getComputedStyle(element).display === 'contents';
            if (part || localName(element) === 'svg' || !isContents && !isPainted(element))
                return part;
            let whole = null;
            for (const child of children(element)) {
                if (--left < 0)
                    break;
                const inner = find(child);
                whole = whole && inner ? union(whole, inner) : whole ?? inner;
            }
            return whole;
        };
        return find(element);
    }

    function watch(element, byMouse, when) {
        next = null;
        if (element === watched)
            return;
        watched = element;
        isPlaceUnknown = Boolean(element) && isUnknown(element);
        foundByMouse = byMouse;
        pointedAt = when;
        if (element)
            ++count;
    }

    // The same for what the mouse is on. That can be seen, even if its place can't be found
    // out: a site can hide from everybody what is in an element.
    function watchFound(element, byMouse, when) {
        if (element === watched)
            return;
        watch(element, byMouse, when);
        isPlaceUnknown ||= Boolean(element) && !seenPart(element);
    }

    // The mouse is on this element. It has to stay there before that counts, unless nothing
    // is pointed at yet.
    function settle(element, byMouse, when) {
        if (!watched || element === watched) {
            next = null;
            watchFound(element, byMouse, when);
        } else if (next?.element === element) {
            next.byMouse ||= byMouse;
            next.when = when;
        } else {
            next = { element, since: performance.now(), byMouse, when };
        }
    }

    // How much a color covers what is behind it, from 0 to 1.
    function opacityOf(color) {
        const alpha = color.startsWith('rgba(') || color.includes('/')
            ? /([\d.]+)\s*\)$/.exec(color) : null;
        return alpha ? Number(alpha[1]) : 1;
    }

    // The color the page is painted on: of the frontmost elements that fill the view.
    function paintedBackground() {
        const root = documentElement(document);
        const scheme = getComputedStyle(root).colorScheme;
        const dark = scheme.includes('dark')
            && (!scheme.includes('light') || matchMedia('(prefers-color-scheme: dark)').matches);
        let color = dark ? 'rgb(18, 18, 18)' : 'rgb(255, 255, 255)';
        const fillsView = element => {
            const box = rectOf(element);
            return box.left <= 0 && box.top <= 0 && box.right >= clientWidth(root)
                && box.bottom >= innerHeight;
        };
        const rootColor = getComputedStyle(root).backgroundColor;
        const body = bodyOf(document);
        const base = opacityOf(rootColor) === 0 && body
            ? getComputedStyle(body).backgroundColor : rootColor;
        if (opacityOf(base) >= 0.5)
            color = base;
        // Hit testing gives paint order, including stacking contexts, rather than DOM
        // sibling order. Work from the back toward the front.
        const covering = elementsAt(document, clientWidth(root) / 2, innerHeight / 2)
            .filter(element => fillsView(element) && isPainted(element, { visibilityProperty: true }));
        for (const element of covering.reverse()) {
            const own = getComputedStyle(element).backgroundColor;
            if (opacityOf(own) >= 0.5)
                color = own;
        }
        return color;
    }

    // Asked for each frame while something is watched, so it is not looked up each time.
    let background = '';
    let backgroundAge = -Infinity;

    function currentBackground() {
        if (documentElement(document) && performance.now() - backgroundAge > 500) {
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
        let element = bodyOf(document);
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

    // Whether an element has no box, and the page doesn't tell where the things in it are.
    function isUnknown(element) {
        const outer = around(element);
        return getComputedStyle(element).display === 'contents' && (!outer || isPainted(outer));
    }

    function report() {
        const part = watched && seenPart(watched);
        const page = scrollingElement(document) ?? documentElement(document);
        const text = JSON.stringify({
            element: watched ? count : 0,
            byMouse: foundByMouse,
            pointedAt,
            seen: Boolean(part) || isPlaceUnknown,
            box: part ? [part.x, part.y, part.width, part.height] : [0, 0, 0, 0],
            scroll: [scrollX, scrollY],
            view: [innerWidth, innerHeight],
            page: [page ? scrollWidth(page) : 0, page ? scrollHeight(page) : 0],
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
        if (!watchesGrowth && documentElement(document)) {
            watchesGrowth = true;
            growth.observe(documentElement(document));
        }
        if (watched && !(isConnected(watched) && defaultView(ownerDocument(watched)))) {
            watched = null;
            next = null;
            pointerIsNew = true;
        }
        // Only after the mouse or the page moved. A value being changed must not make
        // another element slip under a mouse that stands still.
        if (pointer && pointerIsNew)
            settle(elementAt(pointer) ?? watched, mouseMoved, newest);
        if (next && performance.now() - next.since >= settleAfter) {
            const { element, byMouse, when } = next;
            next = null;
            if (isConnected(element))
                watchFound(element, byMouse, when);
        }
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

    function clockTicks(milliseconds) {
        // Blink clamps integer microseconds before exposing milliseconds. Its
        // double subtraction leaves tiny noise on either side of that grid;
        // compare clock units, not that noise (also for zero-width intervals).
        return Math.round(milliseconds * 1000);
    }

    function clockResolution(view) {
        // Blink TimeClamper's fine/coarse resolutions, in microseconds. The
        // frame's isolation capability includes its own permission policy.
        return view.crossOriginIsolated ? 5 : 100;
    }

    function pointerTime(event, view) {
        const stamp = clockTicks(event.timeStamp);
        if (view === window)
            return { earliest: stamp, latest: stamp };
        // Only same-origin frames can forward events here. Their event age
        // cancels their own origin; these top-clock samples bracket that age
        // sample. Adding exposed, independently rounded timeOrigins does not.
        const before = clockTicks(performance.now());
        const age = clockTicks(view.performance.now()) - stamp;
        const after = clockTicks(performance.now());
        // TimeClamper picks the lower OR upper grid point. Include exactly
        // one step each for the child's stamp and now, the top's now, and
        // the top-clock fence this interval is compared with.
        const error = 2 * clockResolution(view) + 2 * clockResolution(window);
        return { earliest: before - age - error, latest: after - age + error };
    }

    function pointerMoved(event, view) {
        // The same place in the same view is not the mouse: the page moved under it.
        // A parent/child frame handoff can keep the screen point but change its target.
        const { screenX: x, screenY: y } = event;
        if (place?.x === x && place.y === y && place.view === view)
            return;
        // Also when it is too old to count: what the page puts there later isn't the mouse.
        place = { x, y, view };
        const time = pointerTime(event, view);
        if (time.latest < clockTicks(newest) || time.latest < clockTicks(passedBy))
            return;
        // Keep a known lower bound, never the far end of a wide interval. Raw
        // choice fences stay intact for the report's millisecond timestamp.
        const when = Math.max(time.earliest / 1000, newest, passedBy);
        newest = when;
        pointer = { x: event.clientX, y: event.clientY, view };
        pointerIsNew = true;
        mouseMoved = true;
        schedule();
    }

    // The last element stays: the mouse has to leave the page to reach its styles.
    function pointerLeft(view) {
        if (pointer?.view === view) {
            pointer = null;
            next = null;
        }
        if (place?.view === view)
            place = null;
    }

    // Right when it happens: until somebody asks, something else can be there.
    function menuAsked(event, view) {
        let point = { x: event.clientX, y: event.clientY, width: 0, height: 0 };
        if (view !== window) {
            for (const frame of framesAround(documentElement(view.document)))
                point = outOfFrame(point, frame);
        }
        menuPlace = {
            x: point.x,
            y: point.y,
            element: elementAt({ x: event.clientX, y: event.clientY, view }),
        };
    }

    // The element at a place in the view. For the place of a menu it is the one that was
    // there then, as long as the page has it. The place is told in whole pixels.
    function elementForMenu(x, y) {
        const known = menuPlace?.element && isConnected(menuPlace.element)
            && Math.abs(menuPlace.x - x) < 2 && Math.abs(menuPlace.y - y) < 2;
        return known ? menuPlace.element : elementInFrames(x, y);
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
        addEventListener('contextmenu', event => {
            if (event.isTrusted)
                listener()?.menuAsked(event, window);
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

    const listener = { pointerMoved, pointerLeft, menuAsked, scrolled };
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
        at: elementForMenu,
        // How much of an element, from 0 to 1, is above the middle of the view.
        partAboveMiddle(element) {
            const box = rectOf(element);
            return Math.min(1, Math.max(0, (innerHeight / 2 - box.top) / (box.height || 1)));
        },
        // The mouse is only passing by. What it was on until this time isn't what it stays on,
        // also when that arrives later.
        passBy(at) {
            passedBy = at ?? performance.now();
            next = null;
            pointer = null;
            pointerIsNew = false;
            mouseMoved = false;
        },
        // The element with this number, as long as it is the pointed one.
        element: number => (number === count ? watched : null),
        // Points at a node without the mouse. It was chosen at this time, or just now when
        // that isn't known.
        watch(node, chosenAt) {
            const when = chosenAt ?? performance.now();
            if (when < newest) {
                // The mouse has moved since. The other side has to hear that it stays.
                pointedAt = newest;
            } else {
                newest = when;
                pointer = null;
                watch(nodeType(node) === Node.ELEMENT_NODE
                    ? node
                    : parentElement(node) ?? hostOf(rootOf(node)),
                      false, when);
                foundByMouse = false;
                pointedAt = when;
            }
            schedule();
        },
    };
    schedule();
})
