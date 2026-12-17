/*
 *  SPDX-FileCopyrightText: 2012 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
 *  SPDX-FileCopyrightText: 2023 ivan tkachenko <me@ratijas.tk>
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

pragma Singleton

import QtQml
import org.kde.ki18n
import org.kde.discover as Discover
import org.kde.discover.app as DiscoverApp

QtObject {
    // Initialized from C++
    property DiscoverWindow window

    function clearStack() {
        window.currentTopLevel = "";
        window.pageStack.clear();
    }

    function openApplicationListSource(origin: string, title: string) {
        openApplicationList({
            originFilter: origin,
            title,
            allBackends: true,
        });
    }

    function openApplicationMime(mime: string) {
        clearStack();

        const mimeTypeComment = app.mimeTypeComment(mime);
        openApplicationList({
            mimeTypeFilter: mime, filterPlatform: DiscoverApp.DiscoverSettings.filterPlatformApps,
            title: KI18n.i18nc("@title:window page title %1 is mimetype description", "Resources for “%1”", mimeTypeComment),
        });
    }

    function openCategory(category: string, search = "") {
        clearStack()
        openApplicationList({ category, search, filterPlatform: DiscoverApp.DiscoverSettings.filterPlatformApps })
    }

    function openApplicationList(props) {
        const page = window.pageStack.push(Qt.resolvedUrl("ApplicationsListPage.qml"), props);
        if (props.search === "") {
            page.clearSearch();
        }
    }

    function openApplication(application: Discover.AbstractResource) {
        console.assert(application)
        window.pageStack.push(Qt.resolvedUrl("ApplicationPage.qml"), { application })
    }

    function openExtends(extending: string, appname: string) {
        window.pageStack.push(Qt.resolvedUrl("ApplicationsListPage.qml"), {
            extending,
            title: KI18n.i18nc("@title:window page title %1 is app name", "Addons for %1", appname),
        });
    }

    function openHome() {
        if (window.globalDrawer.currentSubMenu) {
            window.globalDrawer.resetMenu();
        }
        clearStack();
        const pageUrl = Qt.resolvedUrl(window.topBrowsingComp);
        const page = window.pageStack.push(pageUrl);
        page.clearSearch()
    }
}
