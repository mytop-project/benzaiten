// SPDX-License-Identifier: GPL-3.0-or-later
// Shows which engine draws the tab, and lists the installed engines.
// Switching per site arrives with the site-engine router (M3).
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import com.oniimediaworks.rainbow.benzaiten

QQC2.ToolButton {
    id: chip
    text: EngineHost.available ? EngineHost.engineName : qsTr("No engine")
    display: QQC2.AbstractButton.TextOnly
    Accessible.name: qsTr("Engine: %1").arg(text)
    QQC2.ToolTip.text: qsTr("Engine drawing this tab")
    QQC2.ToolTip.visible: hovered
    onClicked: engines.popup(chip, 0, chip.height)
    QQC2.Menu {
        id: engines
        Repeater {
            model: EngineHost.modules
            QQC2.MenuItem {
                required property var modelData
                text: modelData.name + " " + modelData.engineVersion
                checkable: true
                checked: modelData.name === EngineHost.engineName
                enabled: modelData.compatible
            }
        }
    }
}
