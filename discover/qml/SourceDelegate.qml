/*
 *   SPDX-FileCopyrightText: 2026 Artem Grinev <agrinev98@gmail.com>
 *
 *   SPDX-License-Identifier: LGPL-2.0-or-later
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.ki18n
import org.kde.kirigami as Kirigami

Item {
    id: delegate

    required property int index
    required property var model
    required property bool reorderable

    readonly property ListView view: ListView.view
    readonly property var idx: view.model.index(index, 0)

    component RowButton: QQC2.ToolButton {
        display: QQC2.AbstractButton.IconOnly
        QQC2.ToolTip.text: text
        QQC2.ToolTip.visible: hovered || visualFocus
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    function moveSource(delta: int) {
        if (!delegate.model.sourcesBackend.moveSource(delegate.model.disambiguatedSourceId, delta)) {
            window.showPassiveNotification(delta < 0
                ? KI18n.i18nc("@info:status in passive notification %1, is repository name",
                              "Failed to increase “%1” preference", delegate.model.display)
                : KI18n.i18nc("@info:status in passive notification, %1 is repository name",
                              "Failed to decrease “%1” preference", delegate.model.display))
        }
    }

    // ListItemDragHandle needs the dragged item to be a child of the delegate
    width: view.width
    implicitHeight: entry.implicitHeight

    Kirigami.FormEntry {
        id: entry

        width: parent.width
        height: implicitHeight
        subtitle: delegate.model.toolTip ?? ""
        enabled: delegate.model.display.length > 0 && delegate.model.enabled
        clickEnabled: enabledBox.enabled
        onClicked: enabledBox.animateClick()

        Kirigami.AbstractCard {
            anchors.fill: parent
            z: -1
            visible: dragHandle.dragActive
            highlighted: true
            showClickFeedback: true
        }

        leadingItems: [Kirigami.ListItemDragHandle {
            id: dragHandle

            listItem: entry
            listView: delegate.view
            incrementalMoves: false
            // Proxy rows only match the backend order when nothing is filtered out
            visible: delegate.model.sourcesBackend.canMoveSources && delegate.reorderable

            // Backends replace the row instead of moving it, so only move on drop or from the keyboard
            onMoveRequested: (oldIndex, newIndex) => {
                if (!dragActive) {
                    delegate.moveSource(newIndex - oldIndex)
                }
            }
            onDropped: (oldIndex, newIndex) => {
                if (newIndex >= 0 && newIndex !== oldIndex) {
                    delegate.moveSource(newIndex - oldIndex)
                }
            }
        }, QQC2.CheckBox {
            id: enabledBox

            readonly property /*Qt::CheckState*/ int modelChecked: delegate.model.checkState
            Accessible.name: delegate.model.display
            checked: modelChecked !== Qt.Unchecked
            enabled: delegate.view.model.flags(delegate.idx) & Qt.ItemIsUserCheckable
            onClicked: {
                delegate.view.model.setData(delegate.idx, checkState, Qt.CheckStateRole)
                checked = Qt.binding(() => (modelChecked !== Qt.Unchecked))
            }
            QQC2.ToolTip.visible: hovered || visualFocus
            QQC2.ToolTip.text: KI18n.i18nc("@info:tooltip", "Enable this source")
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }]

        contentItem: QQC2.Label {
            Layout.fillWidth: true
            text: delegate.model.display
        }

        trailingItems: [
            RowButton {
                icon.name: "edit-delete"
                text: KI18n.i18nc("@info;tooltip for button", "Remove repository")
                visible: delegate.model.sourcesBackend.supportsAdding
                onClicked: {
                    const backend = delegate.model.sourcesBackend
                    if (!backend.removeSource(delegate.model.disambiguatedSourceId)) {
                        console.warn("Failed to remove the source", delegate.model.display)
                    }
                }
            },
            RowButton {
                icon.name: Application.layoutDirection === Qt.RightToLeft ? "go-next-symbolic-rtl" : "go-next-symbolic"
                text: KI18n.i18nc("@action:button show packages in repository", "Show contents")
                visible: delegate.model.sourcesBackend.canFilterSources
                onClicked: Navigation.openApplicationListSource(delegate.model.disambiguatedSourceId, delegate.model.display)
            }
        ]
    }
}
