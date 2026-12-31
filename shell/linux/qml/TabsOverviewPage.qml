// SPDX-License-Identifier: GPL-3.0-or-later
// Tabs overview for narrow layouts (design 3.2).
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.ScrollablePage {
    id: page
    property var model
    property var views
    property int current: 0
    signal activated(int index)
    signal closeRequested(int index)
    signal newTabRequested()

    title: qsTr("Tabs")
    actions: [
        Kirigami.Action { text: qsTr("New tab"); icon.name: "tab-new"; onTriggered: page.newTabRequested() }
    ]

    GridView {
        id: grid
        cellWidth: Math.max(Kirigami.Units.gridUnit * 9, width / Math.max(1, Math.floor(width / (Kirigami.Units.gridUnit * 10))))
        cellHeight: Kirigami.Units.gridUnit * 6
        model: page.model
        currentIndex: page.current
        keyNavigationEnabled: true
        focus: true
        delegate: QQC2.ItemDelegate {
            id: card
            required property int index
            readonly property var tabView: page.views.itemAt(index) ? page.views.itemAt(index).view : null
            width: grid.cellWidth - Kirigami.Units.smallSpacing
            height: grid.cellHeight - Kirigami.Units.smallSpacing
            highlighted: index === page.current
            text: tabView && tabView.title ? tabView.title : qsTr("New tab")
            Accessible.name: text
            onClicked: page.activated(index)
            contentItem: ColumnLayout {
                RowLayout {
                    QQC2.Label { Layout.fillWidth: true; text: card.text; elide: Text.ElideRight; font.bold: true }
                    QQC2.ToolButton {
                        icon.name: "tab-close"
                        display: QQC2.AbstractButton.IconOnly
                        text: qsTr("Close tab")
                        onClicked: page.closeRequested(card.index)
                    }
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: tabView ? tabView.host : ""
                    elide: Text.ElideMiddle
                    color: Kirigami.Theme.disabledTextColor
                }
            }
        }
    }
}
