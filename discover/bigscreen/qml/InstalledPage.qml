// SPDX-FileCopyrightText: 2026 Devin Lin <devin@kde.org>
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.bigscreen.ui as BigscreenUI
import org.kde.discover as Discover

BigscreenUI.Page {
    id: root

    title: i18nc("@title", "Installed")

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: Kirigami.Units.gridUnit
        spacing: Kirigami.Units.gridUnit

        AppGrid {
            id: grid

            Layout.fillWidth: true
            Layout.fillHeight: true
            focus: true

            busy: appsModel.busy
            showInstalledState: false
            placeholderIconName: "plasmadiscover"
            placeholderText: i18nc("@info", "No apps installed yet")

            model: Discover.ResourcesProxyModel {
                id: appsModel
                filteredCategoryName: "All Applications"
                stateFilter: Discover.AbstractResource.Installed
                sortRole: Discover.ResourcesProxyModel.NameRole
                sortOrder: Qt.AscendingOrder
            }
        }
    }
}
