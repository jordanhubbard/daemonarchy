import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Material

ApplicationWindow {
    id: root
    visible: true
    width: 1040
    height: 760
    minimumWidth: 780
    minimumHeight: 580
    title: "Omabooth — Daemonarchy Photo Booth"
    color: "#0b090e"

    Material.theme: Material.Dark
    Material.accent: booth.themeAccent
    Material.background: "#0b090e"

    readonly property color colBg: "#0b090e"
    readonly property color colSurface: "#141019"
    readonly property color colStageWell: "#070509"
    readonly property color colPanel: "#1b1522"
    readonly property color colBorder: "#30233b"
    readonly property color colCrimson: booth.themeAccent
    readonly property color colText: "#f3eef6"
    readonly property color colSubtext: "#a599b2"
    readonly property color colMuted: "#6c617a"

    property bool showHelpOverlay: false

    // Keyboard shortcuts — classic Photo Booth + Hyprland/Omarchy muscle memory
    Shortcut {
        sequences: ["Space", "Return"]
        onActivated: booth.triggerShutter()
    }
    Shortcut {
        sequence: "E"
        onActivated: booth.effectsGridOpen = !booth.effectsGridOpen
    }
    Shortcut {
        sequence: "Escape"
        onActivated: {
            if (root.showHelpOverlay) {
                root.showHelpOverlay = false
            } else if (booth.busy) {
                booth.cancelCapture()
            } else if (booth.effectsGridOpen) {
                booth.effectsGridOpen = false
            } else if (booth.selectedShot.length > 0) {
                booth.returnToLive()
            }
        }
    }
    Shortcut { sequence: "M"; onActivated: booth.mirrorEnabled = !booth.mirrorEnabled }
    Shortcut { sequence: "F"; onActivated: booth.flashEnabled = !booth.flashEnabled }
    Shortcut { sequence: "T"; onActivated: booth.timerEnabled = !booth.timerEnabled }
    Shortcut { sequence: "S"; onActivated: booth.captureMode = (booth.captureMode === 0 ? 1 : 0) }
    Shortcut { sequence: "D"; onActivated: booth.demoStage = !booth.demoStage }
    Shortcut { sequence: "?"; onActivated: root.showHelpOverlay = !root.showHelpOverlay }

    Shortcut { sequence: "1"; onActivated: { booth.activeEffect = 0; booth.effectsGridOpen = false } }
    Shortcut { sequence: "2"; onActivated: { booth.activeEffect = 1; booth.effectsGridOpen = false } }
    Shortcut { sequence: "3"; onActivated: { booth.activeEffect = 2; booth.effectsGridOpen = false } }
    Shortcut { sequence: "4"; onActivated: { booth.activeEffect = 3; booth.effectsGridOpen = false } }
    Shortcut { sequence: "5"; onActivated: { booth.activeEffect = 4; booth.effectsGridOpen = false } }
    Shortcut { sequence: "6"; onActivated: { booth.activeEffect = 5; booth.effectsGridOpen = false } }
    Shortcut { sequence: "7"; onActivated: { booth.activeEffect = 6; booth.effectsGridOpen = false } }
    Shortcut { sequence: "8"; onActivated: { booth.activeEffect = 7; booth.effectsGridOpen = false } }
    Shortcut { sequence: "9"; onActivated: { booth.activeEffect = 8; booth.effectsGridOpen = false } }
    Shortcut {
        sequences: ["Delete", "Backspace"]
        onActivated: {
            if (booth.selectedShot.length > 0)
                booth.deleteShot(booth.selectedShot)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ====================================================================
        // TOP VELVET STAGE VALANCE — Daemonarchy x Photo Booth Header
        // ====================================================================
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 54
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#22111b" }
                GradientStop { position: 1.0; color: "#130d18" }
            }

            // Crimson velvet stage trim line along bottom
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 2
                color: Qt.rgba(root.colCrimson.r, root.colCrimson.g, root.colCrimson.b, 0.72)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10

                // Vector Daemonarchy Horned-A Mark
                Canvas {
                    id: daemonCrest
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()
                        ctx.fillStyle = root.colCrimson
                        ctx.beginPath()
                        // Left horn
                        ctx.moveTo(7, 11)
                        ctx.quadraticCurveTo(2, 4, 9, 2)
                        ctx.quadraticCurveTo(9, 7, 11, 9)
                        ctx.closePath()
                        ctx.fill()
                        // Right horn
                        ctx.beginPath()
                        ctx.moveTo(21, 11)
                        ctx.quadraticCurveTo(26, 4, 19, 2)
                        ctx.quadraticCurveTo(19, 7, 17, 9)
                        ctx.closePath()
                        ctx.fill()
                        // Stylized 'A' chevron
                        ctx.strokeStyle = "#f5eff7"
                        ctx.lineWidth = 2.6
                        ctx.lineCap = "round"
                        ctx.lineJoin = "round"
                        ctx.beginPath()
                        ctx.moveTo(6, 25)
                        ctx.lineTo(14, 7)
                        ctx.lineTo(22, 25)
                        ctx.moveTo(9.5, 19)
                        ctx.lineTo(18.5, 19)
                        ctx.stroke()
                    }
                    Connections {
                        target: booth
                        function onThemeChanged() { daemonCrest.requestPaint() }
                    }
                }

                ColumnLayout {
                    spacing: 0
                    Label {
                        text: "OMABOOTH"
                        color: root.colText
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        font.letterSpacing: 2.2
                    }
                    Label {
                        text: "DAEMONARCHY PHOTO BOOTH"
                        color: root.colCrimson
                        font.pixelSize: 9
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.4
                    }
                }

                // Active effect badge
                Rectangle {
                    visible: booth.activeEffect !== 4 || booth.effectsGridOpen
                    radius: 11
                    color: Qt.rgba(root.colCrimson.r, root.colCrimson.g, root.colCrimson.b, 0.22)
                    border.width: 1
                    border.color: root.colCrimson
                    Layout.preferredHeight: 24
                    implicitWidth: effectChipLabel.implicitWidth + 18

                    Label {
                        id: effectChipLabel
                        anchors.centerIn: parent
                        text: booth.effectsGridOpen ? "CHOOSE EFFECT (1–9)" : ("FX · " + booth.activeEffectName.toUpperCase())
                        color: "#ffd9de"
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        font.letterSpacing: 0.8
                    }
                }

                Item { Layout.fillWidth: true }

                // Source / Camera selector pill
                Rectangle {
                    radius: 6
                    color: "#1f1827"
                    border.width: 1
                    border.color: root.colBorder
                    Layout.preferredHeight: 30
                    implicitWidth: camRow.implicitWidth + 20

                    RowLayout {
                        id: camRow
                        anchors.centerIn: parent
                        spacing: 6

                        Rectangle {
                            width: 8
                            height: 8
                            radius: 4
                            color: booth.demoStage ? "#f2b830" : "#34d399"
                        }
                        Label {
                            text: booth.activeSourceLabel + " · " + booth.resolutionLabel
                            color: root.colSubtext
                            font.pixelSize: 11
                            font.family: "monospace"
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (booth.cameras.length > 1 && !booth.demoStage) {
                                booth.activeCameraIndex = (booth.activeCameraIndex + 1) % booth.cameras.length
                            } else {
                                booth.demoStage = !booth.demoStage
                            }
                        }
                    }
                }

                // Quick toggle pills: Mirror, Flash, Timer, Palette, Help
                Repeater {
                    model: [
                        { key: "mirror", label: "Mirror", active: booth.mirrorEnabled },
                        { key: "flash",  label: "Flash",  active: booth.flashEnabled },
                        { key: "timer",  label: "3s",     active: booth.timerEnabled },
                        { key: "theme",  label: booth.daemonPaletteLocked ? "Crimson" : "Theme", active: booth.daemonPaletteLocked }
                    ]
                    delegate: Rectangle {
                        required property var modelData
                        radius: 6
                        Layout.preferredHeight: 30
                        implicitWidth: pillText.implicitWidth + 18
                        color: modelData.active
                            ? Qt.rgba(root.colCrimson.r, root.colCrimson.g, root.colCrimson.b, 0.24)
                            : "#191320"
                        border.width: 1
                        border.color: modelData.active ? root.colCrimson : root.colBorder

                        Label {
                            id: pillText
                            anchors.centerIn: parent
                            text: modelData.label
                            color: modelData.active ? root.colText : root.colSubtext
                            font.pixelSize: 11
                            font.weight: modelData.active ? Font.DemiBold : Font.Normal
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (modelData.key === "mirror") booth.mirrorEnabled = !booth.mirrorEnabled
                                else if (modelData.key === "flash") booth.flashEnabled = !booth.flashEnabled
                                else if (modelData.key === "timer") booth.timerEnabled = !booth.timerEnabled
                                else if (modelData.key === "theme") booth.daemonPaletteLocked = !booth.daemonPaletteLocked
                            }
                        }
                    }
                }

                Rectangle {
                    radius: 15
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    color: root.showHelpOverlay ? root.colCrimson : "#191320"
                    border.width: 1
                    border.color: root.colBorder

                    Label {
                        anchors.centerIn: parent
                        text: "?"
                        color: root.colText
                        font.pixelSize: 13
                        font.weight: Font.Bold
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.showHelpOverlay = !root.showHelpOverlay
                    }
                }
            }
        }

        // ====================================================================
        // MAIN STAGE VIEWPORT — Live Camera / 3x3 Effects Matrix / Shot Review
        // ====================================================================
        Rectangle {
            id: stageWell
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: root.colStageWell

            // Subtle recessed theater stage frame
            Rectangle {
                id: viewfinderBezel
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                anchors.topMargin: 16
                anchors.bottomMargin: 12
                radius: 12
                color: "#050407"
                border.width: 1
                border.color: "#2b1d35"
                clip: true

                // ------------------------------------------------------------
                // 1) LIVE SINGLE VIEWFINDER
                // ------------------------------------------------------------
                Item {
                    anchors.fill: parent
                    anchors.margins: 8
                    visible: !booth.effectsGridOpen && booth.selectedShot.length === 0

                    Image {
                        id: liveFeedImage
                        anchors.fill: parent
                        fillMode: Image.PreserveAspectFit
                        cache: false
                        smooth: true
                        source: !booth.effectsGridOpen
                            ? ("image://booth/live/" + booth.frameSeq)
                            : ""
                    }

                    // Classic subtle corner viewfinder brackets
                    Repeater {
                        model: 4
                        delegate: Item {
                            required property int index
                            width: 22
                            height: 22
                            x: (index % 2 === 0) ? 14 : (parent.width - width - 14)
                            y: (index < 2) ? 14 : (parent.height - height - 14)

                            Rectangle {
                                width: 18
                                height: 2
                                x: (parent.index % 2 === 0) ? 0 : (parent.width - width)
                                y: (parent.index < 2) ? 0 : (parent.height - height)
                                color: Qt.rgba(1, 1, 1, 0.34)
                            }
                            Rectangle {
                                width: 2
                                height: 18
                                x: (parent.index % 2 === 0) ? 0 : (parent.width - width)
                                y: (parent.index < 2) ? 0 : (parent.height - height)
                                color: Qt.rgba(1, 1, 1, 0.34)
                            }
                        }
                    }

                    // Bottom-left active effect badge inside live preview
                    Rectangle {
                        anchors.left: parent.left
                        anchors.bottom: parent.bottom
                        anchors.margins: 16
                        radius: 8
                        color: Qt.rgba(0.06, 0.04, 0.08, 0.78)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.16)
                        height: 30
                        implicitWidth: liveTagLabel.implicitWidth + 20

                        Label {
                            id: liveTagLabel
                            anchors.centerIn: parent
                            text: booth.activeEffectName + (booth.captureMode === 1 ? "  ·  4-Pose Strip" : "")
                            color: root.colText
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                    }
                }

                // ------------------------------------------------------------
                // 2) CLASSIC 3x3 PHOTO BOOTH EFFECTS MATRIX ("Normal" in center)
                // ------------------------------------------------------------
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 10
                    visible: booth.effectsGridOpen

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: "CHOOSE AN EFFECT"
                            color: root.colSubtext
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 1.6
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: "Press 1–9 or click any tile · Center is Normal"
                            color: root.colMuted
                            font.pixelSize: 11
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        columns: 3
                        rows: 3
                        columnSpacing: 12
                        rowSpacing: 12

                        Repeater {
                            model: booth.effects
                            delegate: Rectangle {
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 10
                                color: "#110c17"
                                border.width: booth.activeEffect === modelData.id ? 2 : 1
                                border.color: booth.activeEffect === modelData.id
                                    ? root.colCrimson
                                    : (tileMouse.containsMouse ? "#6a4c7d" : "#2c2137")
                                clip: true

                                Image {
                                    anchors.fill: parent
                                    anchors.margins: 3
                                    anchors.bottomMargin: 30
                                    fillMode: Image.PreserveAspectCrop
                                    cache: false
                                    smooth: true
                                    source: booth.effectsGridOpen
                                        ? ("image://booth/tile/" + modelData.id + "/" + booth.frameSeq)
                                        : ""
                                }

                                // Tile key number chip
                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.margins: 9
                                    width: 22
                                    height: 22
                                    radius: 6
                                    color: Qt.rgba(0.05, 0.03, 0.07, 0.80)
                                    border.width: 1
                                    border.color: booth.activeEffect === modelData.id
                                        ? root.colCrimson
                                        : Qt.rgba(1, 1, 1, 0.22)

                                    Label {
                                        anchors.centerIn: parent
                                        text: String(index + 1)
                                        color: "#f2ecf7"
                                        font.pixelSize: 11
                                        font.family: "monospace"
                                        font.weight: Font.Bold
                                    }
                                }

                                // Bottom caption bar under each effect tile (classic Photo Booth)
                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: 30
                                    color: booth.activeEffect === modelData.id
                                        ? Qt.rgba(root.colCrimson.r, root.colCrimson.g, root.colCrimson.b, 0.28)
                                        : "#15101d"

                                    Label {
                                        anchors.centerIn: parent
                                        text: modelData.name
                                        color: root.colText
                                        font.pixelSize: 12
                                        font.weight: booth.activeEffect === modelData.id ? Font.Bold : Font.Medium
                                    }
                                }

                                MouseArea {
                                    id: tileMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        booth.activeEffect = modelData.id
                                        booth.effectsGridOpen = false
                                    }
                                }
                            }
                        }
                    }
                }

                // ------------------------------------------------------------
                // 3) SELECTED PHOTO / 4-POSE STRIP REVIEW VIEW
                // ------------------------------------------------------------
                Item {
                    anchors.fill: parent
                    anchors.margins: 12
                    visible: !booth.effectsGridOpen && booth.selectedShot.length > 0

                    Image {
                        anchors.fill: parent
                        anchors.bottomMargin: 48
                        fillMode: Image.PreserveAspectFit
                        cache: false
                        smooth: true
                        source: booth.selectedShot.length > 0
                            ? ("image://booth/shot/" + booth.selectedShot)
                            : ""
                    }

                    // Review action bar
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        radius: 10
                        color: "#181220"
                        border.width: 1
                        border.color: root.colBorder
                        height: 40
                        implicitWidth: reviewActions.implicitWidth + 24

                        RowLayout {
                            id: reviewActions
                            anchors.centerIn: parent
                            spacing: 10

                            Button {
                                flat: true
                                text: "← Back to Live Camera"
                                onClicked: booth.returnToLive()
                            }
                            Rectangle { width: 1; height: 20; color: root.colBorder }
                            Button {
                                flat: true
                                text: "Copy"
                                onClicked: booth.copyShotToClipboard(booth.selectedShot)
                            }
                            Button {
                                flat: true
                                text: "Open Folder"
                                onClicked: booth.openPicturesFolder()
                            }
                            Button {
                                flat: true
                                text: "Delete"
                                onClicked: booth.deleteShot(booth.selectedShot)
                            }
                        }
                    }
                }

                // ------------------------------------------------------------
                // COUNTDOWN OVERLAY (3.. 2.. 1.. + 4-Pose Indicator)
                // ------------------------------------------------------------
                Item {
                    anchors.fill: parent
                    visible: booth.busy && booth.countdownValue > 0

                    Rectangle {
                        anchors.centerIn: parent
                        width: 152
                        height: 152
                        radius: 76
                        color: Qt.rgba(0.06, 0.03, 0.08, 0.82)
                        border.width: 3
                        border.color: root.colCrimson

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 2

                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: String(booth.countdownValue)
                                color: "#ffffff"
                                font.pixelSize: 72
                                font.weight: Font.Black
                            }
                            Label {
                                visible: booth.captureMode === 1
                                Layout.alignment: Qt.AlignHCenter
                                text: "POSE " + booth.stripPoseIndex + " / 4"
                                color: root.colCrimson
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 1.2
                            }
                        }
                    }
                }

                // ------------------------------------------------------------
                // XENON SCREEN FLASH OVERLAY (Classic Photo Booth full-white pop)
                // ------------------------------------------------------------
                Rectangle {
                    anchors.fill: parent
                    color: "#ffffff"
                    opacity: booth.flashActive ? 0.94 : 0.0
                    visible: opacity > 0.01
                    Behavior on opacity {
                        NumberAnimation { duration: 190; easing.type: Easing.OutQuad }
                    }
                }

                // ------------------------------------------------------------
                // KEYBOARD SHORTCUTS MODAL CARD
                // ------------------------------------------------------------
                Rectangle {
                    anchors.centerIn: parent
                    width: 420
                    height: 310
                    radius: 12
                    visible: root.showHelpOverlay
                    color: "#16101e"
                    border.width: 1
                    border.color: root.colCrimson

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 20
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: "OMABOOTH SHORTCUTS"
                                color: root.colText
                                font.pixelSize: 13
                                font.weight: Font.Bold
                                font.letterSpacing: 1.4
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                text: "Esc"
                                color: root.colMuted
                                font.family: "monospace"
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: root.colBorder }

                        Repeater {
                            model: [
                                ["Space / Enter", "Snap photo or 4-pose booth strip"],
                                ["E",             "Toggle 3×3 Live Effects Matrix"],
                                ["1 – 9",         "Select effect directly (5 = Normal)"],
                                ["S",             "Switch Single Photo / 4-Pose Strip"],
                                ["M / F / T",     "Toggle Mirror / Screen Flash / 3s Timer"],
                                ["D",             "Toggle Daemonarchy Stage Curtain feed"],
                                ["Delete",        "Delete selected photo from filmstrip"]
                            ]
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                Label {
                                    Layout.preferredWidth: 120
                                    text: modelData[0]
                                    color: root.colCrimson
                                    font.pixelSize: 12
                                    font.family: "monospace"
                                    font.weight: Font.Bold
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: modelData[1]
                                    color: root.colSubtext
                                    font.pixelSize: 12
                                }
                            }
                        }
                    }
                }
            }
        }

        // ====================================================================
        // PHOTO BOOTH FILMSTRIP TRAY
        // ====================================================================
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: booth.shots.length > 0 ? 92 : 42
            color: "#110d16"

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: root.colBorder
            }

            Label {
                anchors.centerIn: parent
                visible: booth.shots.length === 0
                text: "Filmstrip empty — press Space or click the crimson shutter button to snap a pose"
                color: root.colMuted
                font.pixelSize: 12
            }

            ListView {
                id: filmstripList
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                anchors.topMargin: 8
                anchors.bottomMargin: 8
                visible: booth.shots.length > 0
                orientation: ListView.Horizontal
                spacing: 10
                clip: true
                model: booth.shots

                delegate: Rectangle {
                    required property var modelData
                    width: modelData.isStrip ? 76 : 98
                    height: 76
                    radius: 7
                    color: "#1b1423"
                    border.width: booth.selectedShot === modelData.fileName ? 2 : 1
                    border.color: booth.selectedShot === modelData.fileName
                        ? root.colCrimson
                        : "#332640"
                    clip: true

                    Image {
                        anchors.fill: parent
                        anchors.margins: 3
                        fillMode: Image.PreserveAspectCrop
                        cache: false
                        smooth: true
                        source: "image://booth/shot/" + modelData.fileName
                    }

                    Rectangle {
                        visible: modelData.isStrip
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 5
                        radius: 4
                        width: 24
                        height: 15
                        color: root.colCrimson
                        Label {
                            anchors.centerIn: parent
                            text: "4×"
                            color: "#ffffff"
                            font.pixelSize: 9
                            font.weight: Font.Bold
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (booth.selectedShot === modelData.fileName)
                                booth.returnToLive()
                            else
                                booth.selectedShot = modelData.fileName
                        }
                    }
                }
            }
        }

        // ====================================================================
        // CLASSIC PHOTO BOOTH BOTTOM SHUTTER DECK
        //   Left:   Single / 4-Pose Strip mode switch + 3 Countdown Tally LEDs
        //   Center: Signature glowing circular Crimson Shutter Button
        //   Right:  Status readout + "Effects" 3x3 Matrix Button
        // ====================================================================
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 84
            color: root.colSurface

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: root.colBorder
            }

            Item {
                anchors.fill: parent
                anchors.leftMargin: 24
                anchors.rightMargin: 24

                // LEFT CLUSTER: Mode Switcher (1-Up vs 4-Pose Strip) + 3 Tally LEDs
                RowLayout {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 16

                    Rectangle {
                        radius: 9
                        color: "#0d0911"
                        border.width: 1
                        border.color: root.colBorder
                        height: 42
                        width: 168

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 4
                            spacing: 4

                            // Single Shot mode button
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 6
                                color: booth.captureMode === 0 ? root.colPanel : "transparent"
                                border.width: booth.captureMode === 0 ? 1 : 0
                                border.color: root.colCrimson

                                RowLayout {
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Rectangle {
                                        width: 12
                                        height: 12
                                        radius: 2
                                        color: "transparent"
                                        border.width: 1.5
                                        border.color: booth.captureMode === 0 ? root.colCrimson : root.colSubtext
                                    }
                                    Label {
                                        text: "1-Shot"
                                        color: booth.captureMode === 0 ? root.colText : root.colSubtext
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: booth.captureMode = 0
                                }
                            }

                            // 4-Pose Booth Strip mode button
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 6
                                color: booth.captureMode === 1 ? root.colPanel : "transparent"
                                border.width: booth.captureMode === 1 ? 1 : 0
                                border.color: root.colCrimson

                                RowLayout {
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Grid {
                                        columns: 2
                                        spacing: 2
                                        Repeater {
                                            model: 4
                                            Rectangle {
                                                width: 5
                                                height: 5
                                                radius: 1
                                                color: booth.captureMode === 1 ? root.colCrimson : root.colSubtext
                                            }
                                        }
                                    }
                                    Label {
                                        text: "4-Strip"
                                        color: booth.captureMode === 1 ? root.colText : root.colSubtext
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: booth.captureMode = 1
                                }
                            }
                        }
                    }

                    // 3 Classic Photo Booth Countdown Tally Lamps (3 · 2 · 1)
                    RowLayout {
                        spacing: 7
                        Repeater {
                            model: [3, 2, 1]
                            delegate: Rectangle {
                                required property int modelData
                                width: 11
                                height: 11
                                radius: 5.5
                                property bool lit: booth.busy && booth.countdownValue >= modelData
                                color: lit ? root.colCrimson : "#251c2e"
                                border.width: 1
                                border.color: lit ? "#ff8a93" : "#3a2c47"
                            }
                        }
                    }
                }

                // CENTER CLUSTER: Iconic Circular Red Camera Shutter Button
                Rectangle {
                    id: shutterOuterRing
                    anchors.centerIn: parent
                    width: 64
                    height: 64
                    radius: 32
                    color: "#261b30"
                    border.width: 2
                    border.color: shutterMouse.containsMouse ? "#f5eff7" : "#6f5980"

                    Rectangle {
                        anchors.centerIn: parent
                        width: shutterMouse.pressed ? 48 : 52
                        height: width
                        radius: width / 2
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: Qt.lighter(root.colCrimson, 1.28) }
                            GradientStop { position: 1.0; color: Qt.darker(root.colCrimson, 1.25) }
                        }
                        border.width: 1
                        border.color: "#ff9aa2"

                        Behavior on width { NumberAnimation { duration: 80 } }

                        // Aperture / Camera glyph in white
                        Canvas {
                            id: shutterGlyph
                            anchors.centerIn: parent
                            width: 26
                            height: 26
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.reset()
                                ctx.strokeStyle = "#ffffff"
                                ctx.fillStyle = "#ffffff"
                                ctx.lineWidth = 2.0
                                if (booth.busy) {
                                    // Stop square when counting down
                                    ctx.fillRect(7, 7, 12, 12)
                                } else {
                                    // Camera silhouette
                                    ctx.beginPath()
                                    ctx.roundedRect(2, 6, 22, 15, 3, 3)
                                    ctx.stroke()
                                    ctx.beginPath()
                                    ctx.moveTo(8, 6)
                                    ctx.lineTo(10, 3)
                                    ctx.lineTo(16, 3)
                                    ctx.lineTo(18, 6)
                                    ctx.stroke()
                                    ctx.beginPath()
                                    ctx.arc(13, 13.5, 4.2, 0, Math.PI * 2)
                                    ctx.stroke()
                                }
                            }
                            Connections {
                                target: booth
                                function onCaptureStateChanged() { shutterGlyph.requestPaint() }
                            }
                        }
                    }

                    MouseArea {
                        id: shutterMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: booth.triggerShutter()
                    }
                }

                // RIGHT CLUSTER: Status label + Classic "Effects" 3x3 Button
                RowLayout {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 14

                    Label {
                        text: booth.statusText
                        color: root.colSubtext
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.maximumWidth: 230
                    }

                    Rectangle {
                        radius: 9
                        height: 42
                        width: 126
                        color: booth.effectsGridOpen
                            ? Qt.rgba(root.colCrimson.r, root.colCrimson.g, root.colCrimson.b, 0.26)
                            : "#191321"
                        border.width: 1
                        border.color: booth.effectsGridOpen ? root.colCrimson : root.colBorder

                        RowLayout {
                            anchors.centerIn: parent
                            spacing: 8

                            // 3x3 Mini Grid Icon
                            Grid {
                                columns: 3
                                spacing: 2
                                Repeater {
                                    model: 9
                                    Rectangle {
                                        required property int index
                                        width: 4
                                        height: 4
                                        radius: 1
                                        color: index === 4
                                            ? root.colCrimson
                                            : (booth.effectsGridOpen ? "#ffffff" : root.colSubtext)
                                    }
                                }
                            }

                            Label {
                                text: "Effects"
                                color: root.colText
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: booth.effectsGridOpen = !booth.effectsGridOpen
                        }
                    }
                }
            }
        }
    }
}
