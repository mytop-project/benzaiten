// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import com.oniimediaworks.rainbow.benzaiten

Kirigami.ApplicationWindow {
    id: root

    title: currentView && currentView.title ? currentView.title + " — Benzaiten" : "Benzaiten"
    width: 1100
    height: 760
    minimumWidth: 320
    minimumHeight: 400

    // Layout follows width and input, not device type (design 3.1).
    readonly property bool narrow: forceLayout === "narrow" || (forceLayout !== "wide" && width < 720)
    property int currentIndex: 0
    readonly property var currentView: tabRepeater.count > 0 && tabRepeater.itemAt(currentIndex) ? tabRepeater.itemAt(currentIndex).view : null

    // Search engines offered in M0; managed in Settings > Search later.
    readonly property var searchEngines: [
        { name: "DuckDuckGo", template: "https://duckduckgo.com/?q=%s" },
        { name: "Startpage", template: "https://www.startpage.com/do/search?q=%s" },
        { name: "Wikipedia", template: "https://en.wikipedia.org/w/index.php?search=%s" }
    ]
    property int searchEngineIndex: 0
    // What the first tab opens; later windows start empty.
    property string initialText: startText

    onNarrowChanged: EngineHost.testLog("LAYOUT " + (narrow ? "narrow" : "wide"))

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.None
    pageStack.initialPage: browserPage

    ListModel { id: tabs }

    function newTab(text) {
        tabs.append({ startText: text || "" })
        currentIndex = tabs.count - 1
        if (!text)
            focusAddress()
    }
    function closeTab(i) {
        if (tabs.count <= 1) {
            Qt.quit()
            return
        }
        tabs.remove(i)
        if (currentIndex >= tabs.count)
            currentIndex = tabs.count - 1
    }
    function focusAddress() {
        if (narrow)
            editSheet.open()
        else
            addressField.forceActiveFocus(Qt.ShortcutFocusReason)
    }
    function openFromField(text) {
        if (currentView && currentView.openText(text)) {
            editSheet.close()
            currentView.forceActiveFocus()
        }
    }
    function searchFromField(text) {
        if (currentView && currentView.search(text)) {
            editSheet.close()
            currentView.forceActiveFocus()
        }
    }

    Component.onCompleted: {
        EngineHost.testLog("LAYOUT " + (narrow ? "narrow" : "wide"))
        newTab(initialText)
        visible = true
    }

    Shortcut { sequence: "Ctrl+L"; onActivated: root.focusAddress() }
    Shortcut { sequence: "Ctrl+K"; onActivated: root.narrow ? editSheet.open() : searchField.forceActiveFocus(Qt.ShortcutFocusReason) }
    Shortcut { sequence: StandardKey.AddTab; onActivated: root.newTab("") }
    Shortcut { sequence: StandardKey.Close; onActivated: root.closeTab(root.currentIndex) }
    Shortcut { sequence: StandardKey.Back; onActivated: if (root.currentView) root.currentView.goBack() }
    Shortcut { sequence: StandardKey.Forward; onActivated: if (root.currentView) root.currentView.goForward() }
    Shortcut { sequences: [StandardKey.Refresh, "Ctrl+R"]; onActivated: if (root.currentView) root.currentView.reload() }
    Shortcut { sequence: "Escape"; enabled: root.currentView && root.currentView.loading; onActivated: root.currentView.stop() }

    // ---- main menu, shared by both layouts ---------------------------------
    QQC2.Menu {
        id: mainMenu
        QQC2.MenuItem { text: qsTr("Forward"); icon.name: "go-next"; visible: root.narrow; height: visible ? implicitHeight : 0
                        enabled: root.currentView && root.currentView.canGoForward; onTriggered: root.currentView.goForward() }
        QQC2.MenuItem { text: root.currentView && root.currentView.loading ? qsTr("Stop") : qsTr("Reload")
                        icon.name: root.currentView && root.currentView.loading ? "process-stop" : "view-refresh"
                        visible: root.narrow; height: visible ? implicitHeight : 0
                        onTriggered: root.currentView.loading ? root.currentView.stop() : root.currentView.reload() }
        QQC2.MenuSeparator { visible: root.narrow; height: visible ? implicitHeight : 0 }
        QQC2.MenuItem { text: qsTr("New tab"); icon.name: "tab-new"; onTriggered: root.newTab("") }
        QQC2.MenuItem { text: qsTr("New window"); icon.name: "window-new"; onTriggered: Qt.createComponent(Qt.resolvedUrl("Main.qml")).createObject(null, { initialText: "" }) }
        QQC2.MenuSeparator {}
        QQC2.MenuItem { text: qsTr("About engines"); icon.name: "help-about"; onTriggered: root.pageStack.layers.push(aboutEngines) }
        QQC2.MenuItem { text: qsTr("Quit"); icon.name: "application-exit"; visible: !root.narrow; height: visible ? implicitHeight : 0; onTriggered: Qt.quit() }
    }

    // ---- browser page --------------------------------------------------------
    Kirigami.Page {
            id: browserPage
            padding: 0
            globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                // Tab strip (wide)
                RowLayout {
                    visible: !root.narrow
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.TabBar {
                        id: tabBar
                        Layout.fillWidth: true
                        currentIndex: root.currentIndex
                        onCurrentIndexChanged: root.currentIndex = currentIndex
                        Repeater {
                            model: tabs
                            QQC2.TabButton {
                                id: tabButton
                                required property int index
                                readonly property var tabView: tabRepeater.itemAt(index) ? tabRepeater.itemAt(index).view : null
                                width: Math.min(Kirigami.Units.gridUnit * 14, Math.max(Kirigami.Units.gridUnit * 6, tabBar.width / Math.max(1, tabs.count)))
                                text: tabView && tabView.title ? tabView.title : (tabView && tabView.host ? tabView.host : qsTr("New tab"))
                                QQC2.ToolTip.text: text
                                QQC2.ToolTip.visible: hovered
                                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                contentItem: RowLayout {
                                    QQC2.Label { Layout.fillWidth: true; text: tabButton.text; elide: Text.ElideRight }
                                    QQC2.ToolButton {
                                        icon.name: "tab-close"
                                        display: QQC2.AbstractButton.IconOnly
                                        text: qsTr("Close tab")
                                        Accessible.name: qsTr("Close tab %1").arg(tabButton.text)
                                        onClicked: root.closeTab(tabButton.index)
                                    }
                                }
                                TapHandler { acceptedButtons: Qt.MiddleButton; onTapped: root.closeTab(tabButton.index) }
                            }
                        }
                    }
                    QQC2.ToolButton {
                        icon.name: "tab-new"
                        display: QQC2.AbstractButton.IconOnly
                        text: qsTr("New tab")
                        QQC2.ToolTip.text: text
                        QQC2.ToolTip.visible: hovered
                        onClicked: root.newTab("")
                    }
                }

                // Toolbar (wide)
                QQC2.ToolBar {
                    visible: !root.narrow
                    Layout.fillWidth: true
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        QQC2.ToolButton {
                            icon.name: "go-previous"; text: qsTr("Back"); display: QQC2.AbstractButton.IconOnly
                            enabled: root.currentView && root.currentView.canGoBack
                            QQC2.ToolTip.text: text; QQC2.ToolTip.visible: hovered
                            onClicked: root.currentView.goBack()
                        }
                        QQC2.ToolButton {
                            icon.name: "go-next"; text: qsTr("Forward"); display: QQC2.AbstractButton.IconOnly
                            enabled: root.currentView && root.currentView.canGoForward
                            QQC2.ToolTip.text: text; QQC2.ToolTip.visible: hovered
                            onClicked: root.currentView.goForward()
                        }
                        QQC2.ToolButton {
                            readonly property bool busy: root.currentView && root.currentView.loading
                            icon.name: busy ? "process-stop" : "view-refresh"
                            text: busy ? qsTr("Stop") : qsTr("Reload")
                            display: QQC2.AbstractButton.IconOnly
                            QQC2.ToolTip.text: text; QQC2.ToolTip.visible: hovered
                            onClicked: busy ? root.currentView.stop() : root.currentView.reload()
                        }
                        AddressField {
                            id: addressField
                            Layout.fillWidth: true
                            Layout.preferredWidth: 4
                            view: root.currentView
                            onAccepted: root.openFromField(text)
                        }
                        SearchField {
                            id: searchField
                            Layout.fillWidth: true
                            Layout.preferredWidth: 2
                            Layout.maximumWidth: Kirigami.Units.gridUnit * 18
                            engines: root.searchEngines
                            engineIndex: root.searchEngineIndex
                            onEngineChosen: index => root.searchEngineIndex = index
                            onAccepted: root.searchFromField(text)
                        }
                        EngineChip { }
                        QQC2.ToolButton {
                            icon.name: "application-menu"; text: qsTr("Menu"); display: QQC2.AbstractButton.IconOnly
                            QQC2.ToolTip.text: text; QQC2.ToolTip.visible: hovered
                            onClicked: mainMenu.popup(this, 0, height)
                        }
                    }
                }

                QQC2.ProgressBar {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 3
                    visible: root.currentView && root.currentView.loading
                    from: 0; to: 1
                    value: root.currentView ? root.currentView.progress : 0
                    background: Item {}
                }

                // Content
                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: root.currentIndex
                    Repeater {
                        id: tabRepeater
                        model: tabs
                        TabContent {
                            required property string startText
                            searchTemplate: root.searchEngines[root.searchEngineIndex].template
                            onOnionRequested: uri => onionDialog.ask(uri)
                            onI2pRequested: uri => root.pageStack.layers.push(notAvailable, { network: "i2p" })
                            onNewTabRequested: uri => root.newTab(uri)
                            onOpenAboutEngines: root.pageStack.layers.push(aboutEngines)
                            Component.onCompleted: if (startText) view.openText(startText)
                        }
                    }
                }

                // Bottom bar (narrow)
                QQC2.ToolBar {
                    visible: root.narrow
                    Layout.fillWidth: true
                    position: QQC2.ToolBar.Footer
                    contentItem: RowLayout {
                        QQC2.ToolButton {
                            icon.name: "go-previous"; text: qsTr("Back"); display: QQC2.AbstractButton.IconOnly
                            enabled: root.currentView && root.currentView.canGoBack
                            onClicked: root.currentView.goBack()
                        }
                        QQC2.Button {
                            id: addressPill
                            Layout.fillWidth: true
                            flat: false
                            text: root.currentView && root.currentView.host ? root.currentView.host : qsTr("Search or enter address")
                            Accessible.name: qsTr("Address: %1. Edit address or search").arg(text)
                            onClicked: editSheet.open()
                        }
                        QQC2.ToolButton {
                            text: tabs.count > 99 ? "99+" : String(tabs.count)
                            Accessible.name: qsTr("Tabs, %n open", "", tabs.count)
                            onClicked: root.pageStack.layers.push(tabsOverview)
                        }
                        QQC2.ToolButton {
                            icon.name: "application-menu"; text: qsTr("Menu"); display: QQC2.AbstractButton.IconOnly
                            onClicked: mainMenu.popup(this, 0, -mainMenu.implicitHeight)
                        }
                    }
                }
            }
    }

    // ---- narrow edit sheet: address and search stacked ----------------------
    QQC2.Drawer {
        id: editSheet
        edge: Qt.BottomEdge
        width: root.width
        modal: true
        onOpened: {
            sheetAddress.text = root.currentView ? root.currentView.uri : ""
            sheetAddress.selectAll()
            sheetAddress.forceActiveFocus(Qt.PopupFocusReason)
        }
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Heading { level: 4; text: qsTr("Address"); Layout.leftMargin: Kirigami.Units.largeSpacing; Layout.topMargin: Kirigami.Units.largeSpacing }
            QQC2.TextField {
                id: sheetAddress
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                placeholderText: qsTr("Enter address")
                Accessible.name: qsTr("Address")
                onAccepted: root.openFromField(text)
            }
            Kirigami.Heading { level: 4; text: qsTr("Search"); Layout.leftMargin: Kirigami.Units.largeSpacing }
            SearchField {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                engines: root.searchEngines
                engineIndex: root.searchEngineIndex
                onEngineChosen: index => root.searchEngineIndex = index
                onAccepted: root.searchFromField(text)
            }
        }
    }

    OnionDialog {
        id: onionDialog
        parent: root.overlay
        onOpenInTorMode: uri => root.pageStack.layers.push(notAvailable, { network: "tor" })
    }

    Component { id: notAvailable; NotAvailablePage { onOpenInNewTab: uri => { root.pageStack.layers.pop(); root.newTab(uri) } } }
    Component { id: aboutEngines; AboutEnginesPage {} }
    Component {
        id: tabsOverview
        TabsOverviewPage {
            model: tabs
            views: tabRepeater
            current: root.currentIndex
            onActivated: index => { root.currentIndex = index; root.pageStack.layers.pop() }
            onCloseRequested: index => root.closeTab(index)
            onNewTabRequested: { root.pageStack.layers.pop(); root.newTab("") }
        }
    }
}
