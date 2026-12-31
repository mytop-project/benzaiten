// SPDX-License-Identifier: GPL-3.0-or-later
// The address field shows the address only, with the registrable domain
// emphasised (consultation B1). Page content never writes here.
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

QQC2.TextField {
    id: field
    property var view: null

    placeholderText: qsTr("Enter address")
    Accessible.name: qsTr("Address")
    inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
    leftPadding: securityButton.width + Kirigami.Units.smallSpacing * 2
    color: activeFocus ? Kirigami.Theme.textColor : "transparent"

    Connections {
        target: field.view
        function onUriChanged() { if (!field.activeFocus) field.text = field.view.uri }
    }
    onViewChanged: text = view ? view.uri : ""
    onActiveFocusChanged: {
        if (activeFocus) {
            selectAll()
        } else if (view) {
            text = view.uri
        }
    }
    Keys.onEscapePressed: { text = view ? view.uri : ""; if (view) view.forceActiveFocus() }

    QQC2.ToolButton {
        id: securityButton
        anchors.left: parent.left
        anchors.leftMargin: Kirigami.Units.smallSpacing
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height - Kirigami.Units.smallSpacing * 2
        width: height
        display: QQC2.AbstractButton.IconOnly
        readonly property bool secure: field.view && field.view.uri.startsWith("https://")
        icon.name: secure ? "lock" : "unlock"
        text: secure ? qsTr("Secure connection") : qsTr("Not a secure connection")
        QQC2.ToolTip.text: text
        QQC2.ToolTip.visible: hovered
        enabled: field.view && field.view.uri !== ""
    }

    // Emphasised rendering while not editing.
    QQC2.Label {
        anchors.fill: parent
        anchors.leftMargin: field.leftPadding
        anchors.rightMargin: field.rightPadding
        verticalAlignment: Text.AlignVCenter
        visible: !field.activeFocus
        elide: Text.ElideRight
        textFormat: Text.StyledText
        Accessible.ignored: true
        function esc(s) { return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") }
        readonly property color dim: Kirigami.Theme.disabledTextColor
        text: !field.view || field.view.uri === "" ? ""
              : field.view.emphasisDomain === "" ? esc(field.view.uri)
              : "<font color=\"" + dim + "\">" + esc(field.view.emphasisPrefix) + "</font>"
                + esc(field.view.emphasisDomain)
                + "<font color=\"" + dim + "\">" + esc(field.view.emphasisSuffix) + "</font>"
    }
}
