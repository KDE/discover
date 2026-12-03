// SPDX-FileCopyrightText: 2026 Devin Lin <devin@kde.org>
// SPDX-License-Identifier: GPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.bigscreen.ui as BigscreenUI
import org.kde.discover as Discover

BigscreenUI.Page {
    id: root

    title: i18nc("@title", "Updates")

    readonly property bool fetching: updates.isFetching
    readonly property bool progressing: updates.isProgressing
    readonly property bool upToDate: !fetching && !progressing && !updateModel.hasUpdates

    Discover.ResourcesUpdatesModel {
        id: updates
        onPassiveMessage: message => root.BigscreenUI.ApplicationWindow.window.showMessage(message)
        onIsProgressingChanged: {
            if (!isProgressing) {
                prepare();
            }
        }
        Component.onCompleted: {
            if (!isProgressing) {
                prepare();
            }
        }
    }

    Discover.UpdateModel {
        id: updateModel
        backend: updates
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: Kirigami.Units.gridUnit
        spacing: Kirigami.Units.gridUnit

        RowLayout {
            id: actions

            Layout.leftMargin: root.contentMargins.left
            Layout.rightMargin: root.contentMargins.right
            spacing: Kirigami.Units.largeSpacing * 2
            visible: !root.upToDate
            BigscreenUI.KeyNavigationGroup.orientation: Qt.Horizontal

            BigscreenUI.Button {
                id: updateAllButton
                focus: visible
                visible: updateModel.hasUpdates && !root.progressing
                enabled: !root.fetching && updateModel.toUpdateCount > 0
                text: i18nc("@action:button", "Update all")
                icon.name: "update-none"
                onClicked: updates.updateAll()
                KeyNavigation.down: updateList
            }

            BigscreenUI.Button {
                id: cancelButton
                visible: root.progressing && (updates.transaction?.isCancellable ?? false)
                focus: visible
                text: i18nc("@action:button", "Cancel")
                icon.name: "dialog-cancel"
                onClicked: updates.transaction.cancel()
                KeyNavigation.down: updateList
            }

            BigscreenUI.ProgressBar {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 16
                visible: root.fetching || root.progressing
                value: root.progressing ? (updates.transaction?.progress ?? 0) / 100 : Discover.ResourcesModel.fetchingUpdatesProgress / 100
            }

            BigscreenUI.Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: {
                    if (root.fetching) {
                        return i18nc("@info:status", "Checking for updates…");
                    }
                    if (root.progressing) {
                        return updates.transaction?.remainingTimeString
                            ? i18nc("@info:status %1 is a time", "%1 left", updates.transaction.remainingTimeString)
                            : i18nc("@info:status", "Updating…");
                    }
                    if (updateModel.hasUpdates) {
                        return i18ncp("@info %2 is a size like 20 MB", "1 update · %2", "%1 updates · %2", updateModel.toUpdateCount, updateModel.updateSize);
                    }
                    return "";
                }
            }
        }

        BigscreenUI.Label {
            Layout.leftMargin: root.contentMargins.left
            Layout.rightMargin: root.contentMargins.right
            Layout.fillWidth: true
            visible: updates.needsReboot
            text: i18nc("@info", "Restart to finish installing updates.")
            wrapMode: Text.Wrap
        }

        Repeater {
            model: updates.errorMessages
            delegate: BigscreenUI.Label {
                required property string modelData
                Layout.leftMargin: root.contentMargins.left
                Layout.rightMargin: root.contentMargins.right
                Layout.fillWidth: true
                text: modelData
                color: Kirigami.Theme.negativeTextColor
                wrapMode: Text.Wrap
            }
        }

        BigscreenUI.ListView {
            id: updateList

            Layout.fillWidth: true
            Layout.fillHeight: true

            focus: !updateAllButton.visible && !cancelButton.visible
            model: updateModel

            KeyNavigation.priority: KeyNavigation.AfterItem
            KeyNavigation.up: updateAllButton.visible ? updateAllButton : (cancelButton.visible ? cancelButton : null)

            delegate: BigscreenUI.ButtonDelegate {
                id: updateDelegate

                required property Discover.AbstractResource resource
                required property string size
                required property real resourceProgress

                width: ListView.view.rowWidth
                text: resource.name
                description: resource.upgradeText.length > 0 ? resource.upgradeText : resource.availableVersion
                leading: Kirigami.Icon {
                    implicitWidth: Kirigami.Units.iconSizes.large
                    implicitHeight: Kirigami.Units.iconSizes.large
                    source: updateDelegate.resource.icon
                    fallback: "application-x-executable"
                }
                trailing: BigscreenUI.Label {
                    text: root.progressing && updateDelegate.resourceProgress > 0
                        ? i18nc("@info a percentage", "%1%", Math.round(updateDelegate.resourceProgress))
                        : updateDelegate.size
                    color: Kirigami.Theme.disabledTextColor
                }
                onClicked: {
                    if (resource.type === Discover.AbstractResource.Application) {
                        root.BigscreenUI.ApplicationWindow.window.openApplication(resource);
                    }
                }
            }

            BigscreenUI.PlaceholderMessage {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: root.contentMargins.left
                anchors.rightMargin: root.contentMargins.right
                visible: root.upToDate
                focus: root.upToDate
                iconName: "update-none"
                text: i18nc("@info", "Everything is up to date")
                explanation: updates.lastUpdate.getTime() ? i18nc("@info %1 is a date", "Last checked %1", updates.lastUpdate.toLocaleString(Qt.locale(), Locale.ShortFormat)) : ""
                helpfulAction: Kirigami.Action {
                    text: i18nc("@action:button", "Check for updates")
                    icon.name: "view-refresh"
                    enabled: Discover.ResourcesModel.updateAction.enabled
                    onTriggered: Discover.ResourcesModel.updateAction.trigger()
                }
            }
        }
    }
}
