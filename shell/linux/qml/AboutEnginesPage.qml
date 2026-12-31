// SPDX-License-Identifier: GPL-3.0-or-later
// about:engines (design 3.4). Read-only in M0: install, update and remove
// arrive with module packaging in M1.
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import com.oniimediaworks.rainbow.benzaiten

Kirigami.ScrollablePage {
    title: qsTr("About engines")
    Component.onCompleted: EngineHost.testLog("PAGE aboutengines " + EngineHost.modules.length)

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            visible: EngineHost.modules.length === 0
            text: qsTr("No engine is installed")
            explanation: EngineHost.errorText
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: !EngineHost.available && EngineHost.modules.length > 0
            wrapMode: Text.Wrap
            text: EngineHost.errorText
            color: Kirigami.Theme.negativeTextColor
        }
        Repeater {
            model: EngineHost.modules
            Kirigami.FormLayout {
                required property var modelData
                Layout.fillWidth: true
                Kirigami.Separator { Kirigami.FormData.isSection: true; Kirigami.FormData.label: modelData.name }
                QQC2.Label { Kirigami.FormData.label: qsTr("Engine version:"); text: modelData.engineVersion }
                QQC2.Label { Kirigami.FormData.label: qsTr("Running version:"); text: modelData.name === EngineHost.engineName ? EngineHost.engineVersion : qsTr("Not running") }
                QQC2.Label { Kirigami.FormData.label: qsTr("Engine interface:"); text: modelData.reiRange + (modelData.compatible ? "" : qsTr(" (not compatible with this Benzaiten)")) }
                QQC2.Label { Kirigami.FormData.label: qsTr("Platforms:"); text: modelData.platforms }
                QQC2.Label { Kirigami.FormData.label: qsTr("Licence:"); text: modelData.license }
                QQC2.Label { Kirigami.FormData.label: qsTr("Update channel:"); text: modelData.channel }
                QQC2.Label { Kirigami.FormData.label: qsTr("Update status:"); text: qsTr("Updated with the system's packages") }
            }
        }
    }
}
