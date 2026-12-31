// SPDX-License-Identifier: GPL-3.0-or-later
// The search field is separate from the address field (no omnibox).
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

QQC2.TextField {
    id: field
    property var engines: []
    property int engineIndex: 0
    signal engineChosen(int index)

    readonly property string engineName: engines.length > engineIndex ? engines[engineIndex].name : ""
    placeholderText: qsTr("Search with %1").arg(engineName)
    Accessible.name: qsTr("Search with %1").arg(engineName)
    leftPadding: chip.width + Kirigami.Units.smallSpacing * 2
    onAccepted: Qt.callLater(() => field.clear())

    QQC2.ToolButton {
        id: chip
        anchors.left: parent.left
        anchors.leftMargin: Kirigami.Units.smallSpacing
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height - Kirigami.Units.smallSpacing * 2
        icon.name: "search"
        display: QQC2.AbstractButton.IconOnly
        text: qsTr("Choose search engine, now %1").arg(field.engineName)
        QQC2.ToolTip.text: text
        QQC2.ToolTip.visible: hovered
        onClicked: engineMenu.popup(chip, 0, chip.height)
        QQC2.Menu {
            id: engineMenu
            Repeater {
                model: field.engines
                QQC2.MenuItem {
                    required property var modelData
                    required property int index
                    text: modelData.name
                    checkable: true
                    checked: index === field.engineIndex
                    onTriggered: field.engineChosen(index)
                }
            }
        }
    }
}
