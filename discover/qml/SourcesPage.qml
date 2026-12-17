pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.discover as Discover
import org.kde.discover.app as DiscoverApp
import org.kde.kcmutils as KCMUtils
import org.kde.ki18n
import org.kde.kirigami as Kirigami
import org.kde.kirigami.delegates as KD
import org.kde.kitemmodels as KItemModels

DiscoverPage {
    id: page

    property string search
    readonly property string name: title

    clip: true
    title: KI18n.i18nc("@title:window page title", "Settings")

    actions: feedbackLoader.item?.actions ?? [configureUpdatesAction]

    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false

    component Anim: NumberAnimation {
        duration: Kirigami.Units.longDuration
        easing.type: Easing.InOutCubic
    }

    component BackendGroup: ColumnLayout {
        id: backendItem

        required property Discover.AbstractSourcesBackend modelData
        required property KItemModels.KSortFilterProxyModel filteredSources
        required property Component proceedDialog
        required property bool reorderable

        readonly property Discover.AbstractSourcesBackend backend: modelData
        readonly property Discover.AbstractResourcesBackend resourcesBackend: backend.resourcesBackend
        readonly property bool isDefault: Discover.ResourcesModel.currentApplicationBackend === resourcesBackend

        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        visible: sourcesModel.count > 0 || backend.supportsAdding

        KItemModels.KSortFilterProxyModel {
            id: sourcesModel
            sourceModel: backendItem.filteredSources
            filterRowCallback: (row, parent) => backendItem.filteredSources.data(backendItem.filteredSources.index(row, 0, parent), Discover.SourcesModelClass.SourcesBackend) === backendItem.backend
        }

        Connections {
            target: backendItem.backend
            function onPassiveMessage(message) {
                window.showPassiveNotification(message)
            }
            function onProceedRequest(title, description) {
                const dialog = backendItem.proceedDialog.createObject(window, {
                    sourcesBackend: backendItem.backend,
                    title,
                    description,
                })
                dialog.open()
            }
        }

        RowLayout {
            Layout.rightMargin: Kirigami.Units.cornerRadius
            spacing: Kirigami.Units.smallSpacing

            Kirigami.Heading {
                text: resourcesBackend.displayName
                level: 5
                leftPadding: Kirigami.Units.cornerRadius
                font.weight: Font.DemiBold
            }

            // Keeps the header the same height whether or not the toolbar shows any action
            QQC2.ToolButton {
                id: buttonMetrics
                visible: false
                action: makeDefaultAction
            }

            Kirigami.ActionToolBar {
                Layout.fillWidth: true
                Layout.minimumHeight: buttonMetrics.implicitHeight
                alignment: Qt.AlignRight

                Kirigami.Action {
                    id: isDefaultbackendLabelAction

                    visible: backendItem.isDefault
                    displayHint: Kirigami.DisplayHint.KeepVisible
                    displayComponent: QQC2.Label {
                        text: KI18n.i18nc("@info:status this software backend is the default one", "Default")
                        font.weight: Font.DemiBold
                    }
                }

                Component {
                    id: dialogComponent
                    AddSourceDialog {
                        source: backendItem.backend

                        onClosed: {
                            destroy();
                        }
                    }
                }

                Kirigami.Action {
                    id: makeDefaultAction
                    visible: resourcesBackend && resourcesBackend.hasApplications && !backendItem.isDefault

                    text: KI18n.i18nc("@action:button mark source as default", "Make Default")
                    icon.name: "favorite"
                    onTriggered: Discover.ResourcesModel.currentApplicationBackend = backendItem.backend.resourcesBackend
                }

                Component {
                    id: kirigamiAction
                    ConvertDiscoverAction {}
                }

                function mergeActions(moreActions) {
                    const actions = [
                        isDefaultbackendLabelAction,
                        makeDefaultAction
                    ]
                    for (const action of moreActions) {
                        actions.push(kirigamiAction.createObject(this, { action }))
                    }
                    return actions;
                }
                actions: mergeActions(backendItem.backend.actions)
            }
        }

        Kirigami.FormGroup {
            ListView {
                Layout.fillWidth: true
                implicitHeight: contentHeight
                interactive: false
                model: sourcesModel

                add: Transition { Anim { property: "opacity"; from: 0; to: 1 } }
                remove: Transition { Anim { property: "opacity"; to: 0 } }
                displaced: Transition { Anim { property: "y" } }

                delegate: SourceDelegate {
                    reorderable: backendItem.reorderable
                }
            }

            Kirigami.FormSeparator {
                visible: sourcesModel.count > 0 && backendItem.backend.supportsAdding
            }

            Kirigami.FormAction {
                visible: backendItem.backend.supportsAdding
                triggerIcon.name: ""
                action: Kirigami.Action {
                    text: KI18n.i18nc("@action:button add new package repository", "Add Source…")
                    icon.name: "list-add"
                    onTriggered: {
                        const addSourceDialog = dialogComponent.createObject(window, {
                            displayName: backendItem.backend.resourcesBackend.displayName,
                        })
                        addSourceDialog.open()
                    }
                }
            }
        }
    }

    header: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        Repeater {
            model: Discover.SourcesModel.sources

            delegate: Kirigami.InlineMessage {
                id: delegate

                required property Discover.AbstractSourcesBackend modelData

                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                text: modelData.inlineAction?.toolTip ?? ""
                visible: modelData.inlineAction?.visible ?? false
                actions: Kirigami.Action {
                    icon.name: delegate.modelData.inlineAction?.iconName ?? ""
                    text: delegate.modelData.inlineAction?.text ?? ""
                    onTriggered: delegate.modelData.inlineAction?.trigger()
                }
            }
        }
    }

    Kirigami.Form {
        KItemModels.KSortFilterProxyModel {
            id: searchModel
            sourceModel: Discover.SourcesModel
            filterString: page.search
            filterCaseSensitivity: Qt.CaseInsensitive
        }

        Component.onCompleted: Qt.callLater(Discover.SourcesModel.showingNow)

        Kirigami.FormGroup {
            Kirigami.FormEntry {
                title: KI18n.i18nc("@label", "Search")
                contentItem: QQC2.CheckBox {
                    text: KI18n.i18nc("@label", "Only show apps compatible with this device")
                    checked: DiscoverApp.DiscoverSettings.filterPlatformApps
                    onToggled: DiscoverApp.DiscoverSettings.filterPlatformApps = checked
                }
            }
        }

        Repeater {
            model: Discover.SourcesModel.sources

            delegate: BackendGroup {
                filteredSources: searchModel
                proceedDialog: sourceProceedDialog
                reorderable: page.search.length === 0
            }
        }

        Kirigami.FormGroup {
            visible: back.count > 0
            title: KI18n.i18nc("@title:group for list of missing backends", "Missing Backends")

            Repeater {
                id: back
                model: Discover.ResourcesProxyModel {
                    extending: "org.kde.discover.desktop"
                    filterMinimumState: false
                    stateFilter: Discover.AbstractResource.None
                }
                delegate: Kirigami.FormEntry {
                    id: delegate

                    required property int index
                    required property var model
                    required property string name

                    contentItem: KD.IconTitleSubtitle {
                        Layout.fillWidth: true
                        title: delegate.name
                        icon.source: delegate.model.icon
                        subtitle: delegate.model.comment
                    }
                    trailingItems: InstallApplicationButton {
                        application: delegate.model.application
                    }
                }
            }
        }
    }

    children: Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.largeSpacing * 4
        visible: Discover.SourcesModel.sources.length === 0
        text: KI18n.i18nc("@info placeholdermessage text", "Unable to load sources")
    }

    Kirigami.Action {
        id: configureUpdatesAction
        text: KI18n.i18nc("@action:inmenu opens updates kcm", "Configure Updates…")
        displayHint: Kirigami.DisplayHint.AlwaysHide
        onTriggered: {
            KCMUtils.KCMLauncher.openSystemSettings("kcm_updates");
        }
    }

    Component {
        id: sourceProceedDialog
        Kirigami.OverlaySheet {
            id: sheet

            property Discover.AbstractSourcesBackend sourcesBackend
            property alias description: descriptionLabel.text
            property bool acted: false

            parent: page.QQC2.Overlay.overlay
            showCloseButton: false

            implicitWidth: Kirigami.Units.gridUnit * 30

            Kirigami.SelectableLabel {
                id: descriptionLabel
                width: parent.width
                textFormat: TextEdit.RichText
                wrapMode: TextEdit.Wrap
            }

            footer: QQC2.DialogButtonBox {
                QQC2.Button {
                    QQC2.DialogButtonBox.buttonRole: QQC2.DialogButtonBox.AcceptRole
                    text: KI18n.i18nc("@action:button", "Proceed")
                    icon.name: "dialog-ok"
                }

                QQC2.Button {
                    QQC2.DialogButtonBox.buttonRole: QQC2.DialogButtonBox.RejectRole
                    text: KI18n.i18nc("@action:button", "Cancel")
                    icon.name: "dialog-cancel"
                }

                onAccepted: {
                    sheet.sourcesBackend.proceed()
                    sheet.acted = true
                    sheet.close()
                }

                onRejected: {
                    sheet.sourcesBackend.cancel()
                    sheet.acted = true
                    sheet.close()
                }
            }

            onOpened: {
                descriptionLabel.forceActiveFocus(Qt.PopupFocusReason);
            }

            onClosed: {
                if (!acted) {
                    sourcesBackend.cancel()
                }
                destroy();
            }
        }
    }
}
