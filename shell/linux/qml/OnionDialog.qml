// SPDX-License-Identifier: GPL-3.0-or-later
// The .onion confirmation, worded as spec 0.6 section 8.4. No is the
// safe default. The address is never loaded in a normal tab.
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import com.oniimediaworks.rainbow.benzaiten

QQC2.Dialog {
    id: dialog
    property string uri
    signal openInTorMode(string uri)

    function ask(u) {
        uri = u
        explanation.visible = false
        open()
    }

    modal: true
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - Kirigami.Units.gridUnit * 2 : 480, Kirigami.Units.gridUnit * 30)
    title: qsTr("You've attempted to access a Tor link (*.onion).")
    onOpened: {
        EngineHost.testLog("DIALOG onion " + uri)
        noButton.forceActiveFocus(Qt.PopupFocusReason)
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Was this intentional? Onion sites only open in Tor mode. If you continue, this link will open in Tor mode, which runs in its own window with restricted settings.")
        }
        QQC2.Button {
            flat: true
            text: qsTr("What is Tor mode?")
            onClicked: explanation.visible = !explanation.visible
        }
        QQC2.Label {
            id: explanation
            Layout.fillWidth: true
            visible: false
            wrapMode: Text.Wrap
            text: qsTr("Tor mode is best-effort Tor routing in a separate, locked-down window. It is not a replacement for Tor Browser, which the Tor Project recommends for using Tor.")
        }
    }

    footer: QQC2.DialogButtonBox {
        QQC2.Button {
            id: noButton
            text: qsTr("No")
            QQC2.DialogButtonBox.buttonRole: QQC2.DialogButtonBox.RejectRole
        }
        QQC2.Button {
            text: qsTr("Yes, open in Tor mode")
            QQC2.DialogButtonBox.buttonRole: QQC2.DialogButtonBox.AcceptRole
        }
    }
    onAccepted: openInTorMode(uri)
    onRejected: EngineHost.testLog("DIALOG onion declined")
}
