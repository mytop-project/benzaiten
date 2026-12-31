// SPDX-License-Identifier: GPL-3.0-or-later
// Shown until Tor mode and I2P mode exist (M5). Never loads the address.
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import com.oniimediaworks.rainbow.benzaiten

Kirigami.Page {
    id: page
    property string network: "tor"
    signal openInNewTab(string uri)
    title: network === "tor" ? qsTr("Tor mode isn't available") : qsTr("I2P mode isn't available")
    Component.onCompleted: EngineHost.testLog("NOTAVAILABLE " + network)

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 28)
        spacing: Kirigami.Units.largeSpacing
        Kirigami.Heading {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            text: page.title
        }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            text: page.network === "tor"
                  ? qsTr("This version of Benzaiten doesn't include Tor mode yet, so the onion address was not opened. Nothing was sent. Tor Browser opens onion sites safely.")
                  : qsTr("This version of Benzaiten doesn't include I2P mode yet, so the I2P address was not opened. Nothing was sent. I2P's own guide explains how to set up a browser for I2P.")
        }
        QQC2.Button {
            Layout.alignment: Qt.AlignHCenter
            highlighted: true
            focus: true
            text: page.network === "tor" ? qsTr("Get Tor Browser") : qsTr("Open I2P's setup guide")
            onClicked: page.openInNewTab(page.network === "tor"
                                         ? "https://www.torproject.org/download/"
                                         : "https://i2p.net/en/docs/guides/gettingstarted/")
        }
    }
}
