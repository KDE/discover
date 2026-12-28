/*
 *   SPDX-FileCopyrightText: 2026 Vidhan Raut <rautvidhan31@gmail.com>
 *
 *   SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

import QtQuick
import org.kde.discover as Discover

DiscoverTest {
    function test_updateDetailsAfterScrolling() {
        app.openMode("Update");
        const page = appRoot.pageStack.currentItem;
        if (page.state === "fetching") {
            verify(waitForSignal(page, "stateChanged"));
        }
        compare(page.state, "has-updates");

        const view = page.flickable;
        // Make the visible rows differ from the source rows.
        view.model.filterRowCallback = row => row !== 0;
        verify(waitForRendering());

        const resource = view.itemAtIndex(1).model.resource;
        view.itemAtIndex(1).click();
        verify(view.itemAtIndex(1).model.changelog.length > 0);

        view.positionViewAtEnd();
        verify(waitForRendering());
        compare(view.itemAtIndex(1), null);

        view.positionViewAtBeginning();
        verify(waitForRendering());
        const expanded = view.itemAtIndex(1).model;
        compare(expanded.resource, resource);
        verify(expanded.extended);
        verify(expanded.changelog.length > 0);
        compare(view.itemAtIndex(0).model.changelog.length, 0, "The first row must stay unloaded");

        checkScrollingThroughExpandedUpdates(view);
    }

    function checkScrollingThroughExpandedUpdates(view) {
        // Scroll back from short rows into alternating short and tall rows.
        const model = view.model;
        for (let row = 1; row < 16; row += 2) {
            verify(model.setData(model.index(row, 0), true, Discover.UpdateModel.ExtendedRole));
        }
        verify(waitForRendering());
        view.positionViewAtIndex(20, ListView.Beginning);
        verify(waitForRendering());

        // The row one step above the center should move to the center.
        const x = view.width / 2;
        const step = Math.floor(view.height / 5);
        for (let i = 0; i < 12; ++i) {
            const expected = view.indexAt(x, view.contentY + view.height / 2 - step);
            view.contentY -= step;
            verify(waitForRendering());
            compare(view.indexAt(x, view.contentY + view.height / 2), expected, "Scrolling up jumped to a different update");
        }
    }
}
