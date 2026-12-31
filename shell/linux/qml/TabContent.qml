// SPDX-License-Identifier: GPL-3.0-or-later
// One tab: the engine's page plus the states the shell draws itself
// (design 3.1: failed, certificate, stopped, no engine, new tab).
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import com.oniimediaworks.rainbow.benzaiten

Item {
    id: tab
    property alias view: page
    property alias searchTemplate: page.searchTemplate
    signal onionRequested(string uri)
    signal i2pRequested(string uri)
    signal newTabRequested(string uri)
    signal openAboutEngines()

    BrowserView {
        id: page
        anchors.fill: parent
        focus: true
        Accessible.role: Accessible.Pane
        Accessible.name: title ? title : qsTr("Page")
        onOnionRequested: uri => tab.onionRequested(uri)
        onI2pRequested: uri => tab.i2pRequested(uri)
        onNewTabRequested: uri => tab.newTabRequested(uri)
        function logState() {
            if (pageState === BrowserView.Failed) EngineHost.testLog("STATE failed")
            else if (pageState === BrowserView.Crashed) EngineHost.testLog("STATE crashed")
            else if (pageState === BrowserView.TlsError) EngineHost.testLog("STATE tls")
            else if (pageState === BrowserView.NoEngine) EngineHost.testLog("STATE noengine")
        }
        onPageStateChanged: logState()
        // The no-engine state is set before QML connects to the signal.
        Component.onCompleted: logState()
    }

    // Shell-drawn states cover the page.
    Rectangle {
        anchors.fill: parent
        color: Kirigami.Theme.backgroundColor
        visible: page.pageState === BrowserView.Blank || page.pageState === BrowserView.Failed
                 || page.pageState === BrowserView.TlsError || page.pageState === BrowserView.Crashed
                 || page.pageState === BrowserView.NoEngine

        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(parent.width - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 28)
            spacing: Kirigami.Units.largeSpacing

            Kirigami.Icon {
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: Kirigami.Units.iconSizes.huge
                implicitHeight: implicitWidth
                source: page.pageState === BrowserView.TlsError ? "security-low"
                      : page.pageState === BrowserView.Blank ? "internet-web-browser"
                      : "dialog-warning"
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: {
                    switch (page.pageState) {
                    case BrowserView.Failed: return qsTr("This page didn't load")
                    case BrowserView.TlsError: return qsTr("The connection to %1 isn't secure").arg(page.host || qsTr("this site"))
                    case BrowserView.Crashed: return qsTr("This page stopped")
                    case BrowserView.NoEngine: return qsTr("No engine can show pages")
                    default: return qsTr("New tab")
                    }
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: {
                    switch (page.pageState) {
                    case BrowserView.Failed: return page.errorText ? qsTr("%1\n%2").arg(page.failedUri).arg(page.errorText) : page.failedUri
                    case BrowserView.TlsError: return qsTr("Someone could be pretending to be this site. Benzaiten stopped before sending anything to it.")
                    case BrowserView.Crashed: return qsTr("The page's process ended. Other tabs are not affected.")
                    case BrowserView.NoEngine: return page.errorText
                    default: return qsTr("Type an address or search above.")
                    }
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: page.pageState === BrowserView.TlsError && detailsButton.checked
                font: Kirigami.Theme.smallFont
                text: page.failedUri + "\n" + page.errorText
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: Kirigami.Units.largeSpacing
                visible: page.pageState !== BrowserView.Blank
                QQC2.Button {
                    id: primary
                    highlighted: true
                    focus: visible
                    text: {
                        switch (page.pageState) {
                        case BrowserView.Failed: return qsTr("Try again")
                        case BrowserView.TlsError: return qsTr("Go back")
                        case BrowserView.Crashed: return qsTr("Reload")
                        case BrowserView.NoEngine: return qsTr("Open About engines")
                        default: return ""
                        }
                    }
                    onClicked: {
                        switch (page.pageState) {
                        case BrowserView.TlsError: page.canGoBack ? page.goBack() : page.loadTrusted("about:blank"); break
                        case BrowserView.NoEngine: tab.openAboutEngines(); break
                        default: page.reload()
                        }
                    }
                }
                QQC2.Button {
                    text: qsTr("Back")
                    visible: page.pageState === BrowserView.Failed && page.canGoBack
                    onClicked: page.goBack()
                }
                QQC2.Button {
                    id: detailsButton
                    text: qsTr("Details")
                    checkable: true
                    visible: page.pageState === BrowserView.TlsError
                }
            }
        }
    }
}
