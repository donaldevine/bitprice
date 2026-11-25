import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 920
    height: 580
    minimumWidth: 680
    minimumHeight: 460
    visible: true
    title: "Bitprice"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool popupOpen: help.opened || currencyPopup.opened
    readonly property color surfaceColor: theme.colors.lighter_background || theme.background
    readonly property color borderColor: theme.colors.selection || theme.colors.muted
    readonly property color mutedColor: Qt.alpha(theme.foreground, 0.65)
    readonly property color positiveColor: theme.colors.green || "#9ece6a"
    readonly property color negativeColor: theme.colors.red || "#f7768e"
    readonly property int textAlign: Text.AlignLeft

    onActiveChanged: backend.setWindowActive(active)

    function formatMoney(value, decimals, symbol, _lang) {
        var num = Number(Math.abs(value)).toLocaleString(Qt.locale(), 'f', decimals)
        var sign = value < 0 ? "-" : ""
        if (symbol === "kr" || symbol === "zł" || symbol === "CHF")
            return sign + num + " " + symbol
        return sign + symbol + num
    }

    function formatPercent(value, _lang) {
        var sign = value > 0 ? "+" : (value < 0 ? "-" : "")
        return sign + Number(Math.abs(value)).toLocaleString(Qt.locale(), 'f', 2) + "%"
    }

    function formatRatio(value, decimals, _lang) {
        return Number(value).toLocaleString(Qt.locale(), 'f', decimals)
    }

    function formatInteger(value, _lang) {
        return Number(Math.round(value)).toLocaleString(Qt.locale(), 'f', 0)
    }

    function formatTime(dt, _lang) {
        return Qt.formatTime(dt, Qt.locale().timeFormat(Locale.ShortFormat))
    }

    function errorMessage(code) {
        if (code === "network")
            return qsTr("Could not reach exchange")
        if (code === "unavailable")
            return qsTr("Market unavailable")
        if (code === "parse")
            return qsTr("Unexpected exchange response")
        return ""
    }

    function openCurrencyPicker() {
        var idx = backend.currencies.indexOf(backend.currency)
        currencyList.currentIndex = idx >= 0 ? idx : 0
        currencyPopup.open()
    }

    Shortcut {
        sequence: "?"
        enabled: !currencyPopup.opened
        onActivated: help.opened ? help.close() : help.open()
    }
    Shortcut {
        sequence: "Q"
        enabled: !win.popupOpen
        onActivated: Qt.quit()
    }
    Shortcut {
        sequence: "Space"
        enabled: !win.popupOpen
        onActivated: backend.refresh()
    }
    Shortcut {
        sequence: "R"
        enabled: !win.popupOpen
        onActivated: backend.refresh()
    }
    Shortcut {
        sequence: "P"
        enabled: !win.popupOpen
        onActivated: backend.toggleAutoRefresh()
    }
    Shortcut {
        sequence: "C"
        enabled: !help.opened
        onActivated: currencyPopup.opened ? currencyPopup.close() : win.openCurrencyPicker()
    }
    Shortcut {
        sequence: "["
        enabled: !win.popupOpen
        onActivated: backend.cycleCurrency(-1)
    }
    Shortcut {
        sequence: "]"
        enabled: !win.popupOpen
        onActivated: backend.cycleCurrency(1)
    }

    component PriceCard: Rectangle {
        id: card
        property string ticker: ""
        property string assetName: ""
        property string exchange: ""
        property bool loaded: false
        property real price: 0
        property bool hasChange24h: false
        property real change24h: 0
        property bool hasRange24h: false
        property real high24h: 0
        property real low24h: 0
        property string bottomLeftLabel: ""
        property string bottomLeftValue: "—"
        property string bottomRightLabel: ""
        property string bottomRightValue: "—"
        property bool converted: false
        property string errorCode: ""
        property string errorDetail: ""
        property string priceObjectName: ""

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.fillHeight: true
        radius: theme.radius
        color: win.surfaceColor
        border.color: win.borderColor
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: theme.accent
                    implicitWidth: tickerLabel.implicitWidth + 16
                    implicitHeight: tickerLabel.implicitHeight + 8

                    Label {
                        id: tickerLabel
                        anchors.centerIn: parent
                        text: card.ticker
                        color: theme.accentForeground
                        font.pixelSize: 13
                        font.bold: true
                    }
                }

                Label {
                    text: card.assetName + " · " + card.ticker + "/" + backend.currency
                    color: theme.foreground
                    font.pixelSize: 15
                    font.bold: true
                    horizontalAlignment: win.textAlign
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Rectangle {
                    visible: card.converted
                    radius: Math.min(4, theme.radius)
                    color: "transparent"
                    border.color: win.borderColor
                    border.width: 1
                    implicitWidth: convertedLabel.implicitWidth + 12
                    implicitHeight: convertedLabel.implicitHeight + 6

                    Label {
                        id: convertedLabel
                        anchors.centerIn: parent
                        text: qsTr("via USD")
                        color: win.mutedColor
                        font.pixelSize: 11
                    }
                }

                Label {
                    text: card.exchange
                    color: win.mutedColor
                    font.pixelSize: 13
                }
            }

            Label {
                objectName: card.priceObjectName
                Layout.fillWidth: true
                Layout.topMargin: 6
                text: card.loaded
                      ? win.formatMoney(card.price, backend.currencyDecimals, backend.currencySymbol, translator.language)
                      : (card.errorCode !== "" ? qsTr("Unavailable") : qsTr("Loading…"))
                color: card.loaded ? theme.foreground : (card.errorCode !== "" ? win.negativeColor : win.mutedColor)
                font.pixelSize: 40
                font.bold: true
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 22
                horizontalAlignment: win.textAlign
                elide: Text.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    visible: card.loaded && card.hasChange24h
                    radius: Math.min(4, theme.radius)
                    color: card.change24h >= 0 ? Qt.alpha(win.positiveColor, 0.16) : Qt.alpha(win.negativeColor, 0.16)
                    implicitWidth: changeLabel.implicitWidth + 14
                    implicitHeight: changeLabel.implicitHeight + 6

                    Label {
                        id: changeLabel
                        anchors.centerIn: parent
                        text: win.formatPercent(card.change24h, translator.language)
                        color: card.change24h >= 0 ? win.positiveColor : win.negativeColor
                        font.pixelSize: 13
                        font.bold: true
                    }
                }

                Label {
                    visible: card.loaded
                    text: card.hasChange24h ? qsTr("24h") : qsTr("Spot price")
                    color: win.mutedColor
                    font.pixelSize: 13
                }

                Item { Layout.fillWidth: true }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 4
                Layout.preferredHeight: 1
                color: win.borderColor
                opacity: 0.6
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 16
                rowSpacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: win.textAlign
                        text: qsTr("24h High")
                        color: win.mutedColor
                        font.pixelSize: 12
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: win.textAlign
                        text: card.loaded && card.hasRange24h
                              ? win.formatMoney(card.high24h, backend.currencyDecimals, backend.currencySymbol, translator.language)
                              : "—"
                        color: theme.foreground
                        font.pixelSize: 15
                        font.bold: true
                        elide: Text.ElideRight
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: win.textAlign
                        text: qsTr("24h Low")
                        color: win.mutedColor
                        font.pixelSize: 12
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: win.textAlign
                        text: card.loaded && card.hasRange24h
                              ? win.formatMoney(card.low24h, backend.currencyDecimals, backend.currencySymbol, translator.language)
                              : "—"
                        color: theme.foreground
                        font.pixelSize: 15
                        font.bold: true
                        elide: Text.ElideRight
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: win.textAlign
                        text: card.bottomLeftLabel
                        color: win.mutedColor
                        font.pixelSize: 12
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: win.textAlign
                        text: card.loaded ? card.bottomLeftValue : "—"
                        color: theme.foreground
                        font.pixelSize: 15
                        font.bold: true
                        elide: Text.ElideRight
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: win.textAlign
                        text: card.bottomRightLabel
                        color: win.mutedColor
                        font.pixelSize: 12
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: win.textAlign
                        text: card.loaded ? card.bottomRightValue : "—"
                        color: theme.foreground
                        font.pixelSize: 15
                        font.bold: true
                        elide: Text.ElideRight
                    }
                }
            }

            Rectangle {
                visible: card.errorCode !== ""
                Layout.fillWidth: true
                Layout.topMargin: 4
                radius: Math.min(4, theme.radius)
                color: Qt.alpha(win.negativeColor, 0.14)
                border.color: Qt.alpha(win.negativeColor, 0.45)
                border.width: 1
                implicitHeight: errorText.implicitHeight + 16

                Label {
                    id: errorText
                    anchors.fill: parent
                    anchors.margins: 8
                    horizontalAlignment: win.textAlign
                    text: win.errorMessage(card.errorCode)
                          + (card.errorDetail !== "" ? " — " + card.errorDetail : "")
                    color: win.negativeColor
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }

            Item { Layout.fillHeight: true }
        }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 28
            spacing: 20

            // Header: title, live status, currency picker, pause, refresh.
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Label {
                    text: "Bitprice"
                    font.pixelSize: 22
                    font.bold: true
                    color: theme.foreground
                }

                Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: win.surfaceColor
                    border.color: win.borderColor
                    border.width: 1
                    implicitWidth: statusRow.implicitWidth + 16
                    implicitHeight: statusRow.implicitHeight + 8

                    RowLayout {
                        id: statusRow
                        anchors.centerIn: parent
                        spacing: 6

                        Rectangle {
                            Layout.preferredWidth: 8
                            Layout.preferredHeight: 8
                            radius: 4
                            color: backend.refreshing
                                   ? theme.accent
                                   : (!backend.autoRefresh
                                      ? win.mutedColor
                                      : ((backend.btcErrorCode !== "" && backend.xbtErrorCode !== "")
                                         ? win.negativeColor
                                         : win.positiveColor))
                        }

                        Label {
                            objectName: "statusLabel"
                            text: backend.refreshing
                                  ? qsTr("Updating…")
                                  : (backend.autoRefresh ? qsTr("Live") : qsTr("Paused"))
                            font.pixelSize: 12
                            color: theme.foreground
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    id: currencyButton
                    objectName: "currencyButton"
                    text: backend.currency + " · " + backend.currencySymbol
                    flat: false
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: win.openCurrencyPicker()
                    background: Rectangle {
                        implicitWidth: 96
                        implicitHeight: 36
                        radius: theme.radius
                        color: currencyButton.down
                               ? win.borderColor
                               : (currencyButton.hovered ? Qt.alpha(theme.foreground, 0.10) : win.surfaceColor)
                        border.color: win.borderColor
                        border.width: 1
                    }
                }

                Button {
                    id: pauseButton
                    objectName: "pauseButton"
                    text: backend.autoRefresh ? qsTr("Pause") : qsTr("Resume")
                    flat: true
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: backend.toggleAutoRefresh()
                }

                Button {
                    id: refreshButton
                    objectName: "refreshButton"
                    text: qsTr("Refresh")
                    highlighted: true
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: backend.refresh()
                    background: Rectangle {
                        implicitWidth: 96
                        implicitHeight: 36
                        radius: theme.radius
                        color: refreshButton.down
                               ? Qt.darker(theme.accent, 1.15)
                               : (refreshButton.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent)
                    }
                    // A highlighted button colors its caption by Material's own
                    // rule, not Material.foreground, so it can't read on every accent.
                    contentItem: Label {
                        text: refreshButton.text
                        font: refreshButton.font
                        color: theme.accentForeground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            // Two live Bitcoin feeds side by side: BTC (Coinbase) and XBT (Bitcoin Blake2b via xbt.live).
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 20

                PriceCard {
                    ticker: "BTC"
                    assetName: qsTr("Bitcoin")
                    exchange: "Coinbase"
                    priceObjectName: "btcPrice"
                    loaded: backend.btcLoaded
                    price: backend.btcPrice
                    hasChange24h: backend.btcHasChange24h
                    change24h: backend.btcChange24h
                    hasRange24h: backend.btcHasRange24h
                    high24h: backend.btcHigh24h
                    low24h: backend.btcLow24h
                    bottomLeftLabel: qsTr("Sats per %1").arg(backend.currency)
                    bottomLeftValue: backend.satsPerUnit > 0
                                     ? qsTr("%1 sats").arg(win.formatInteger(backend.satsPerUnit, translator.language))
                                     : "—"
                    bottomRightLabel: qsTr("Feed")
                    bottomRightValue: qsTr("Direct")
                    converted: backend.btcConverted
                    errorCode: backend.btcErrorCode
                    errorDetail: backend.btcErrorDetail
                }

                PriceCard {
                    ticker: "XBT"
                    assetName: qsTr("Bitcoin Blake2b")
                    exchange: "xbt.live"
                    priceObjectName: "xbtPrice"
                    loaded: backend.xbtLoaded
                    price: backend.xbtPrice
                    hasChange24h: backend.xbtHasChange24h
                    change24h: backend.xbtChange24h
                    hasRange24h: backend.xbtHasRange24h
                    high24h: backend.xbtHigh24h
                    low24h: backend.xbtLow24h
                    bottomLeftLabel: backend.xbtHasBidAsk ? qsTr("Bid") : qsTr("Source")
                    bottomLeftValue: backend.xbtHasBidAsk
                                     ? win.formatMoney(backend.xbtBid, backend.currencyDecimals, backend.currencySymbol, translator.language)
                                     : (backend.xbtSource !== "" ? backend.xbtSource : "xbt.live")
                    bottomRightLabel: backend.xbtHasBidAsk ? qsTr("Ask") : qsTr("24h Volume")
                    bottomRightValue: backend.xbtHasBidAsk
                                      ? win.formatMoney(backend.xbtAsk, backend.currencyDecimals, backend.currencySymbol, translator.language)
                                      : (backend.xbtHasVolume24h
                                         ? win.formatMoney(backend.xbtVolume24h, 0, backend.currencySymbol, translator.language)
                                         : "—")
                    converted: backend.xbtConverted
                    errorCode: backend.xbtErrorCode
                    errorDetail: backend.xbtErrorDetail
                }
            }

            // Comparison strip: XBT/BTC exchange ratio and XBT 24h volume.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: comparisonRow.implicitHeight + 24
                radius: theme.radius
                color: win.surfaceColor
                border.color: win.borderColor
                border.width: 1

                RowLayout {
                    id: comparisonRow
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    anchors.topMargin: 12
                    anchors.bottomMargin: 12
                    spacing: 24

                    ColumnLayout {
                        spacing: 2
                        Label {
                            text: qsTr("1 XBT in BTC")
                            color: win.mutedColor
                            font.pixelSize: 12
                        }
                        Label {
                            objectName: "xbtInBtcLabel"
                            text: backend.hasComparison
                                  ? win.formatRatio(backend.xbtInBtc, 6, translator.language) + " BTC"
                                  : "—"
                            color: theme.foreground
                            font.pixelSize: 15
                            font.bold: true
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                        color: win.borderColor
                        opacity: 0.6
                    }

                    ColumnLayout {
                        spacing: 2
                        Label {
                            text: qsTr("1 BTC in XBT")
                            color: win.mutedColor
                            font.pixelSize: 12
                        }
                        Label {
                            objectName: "btcInXbtLabel"
                            text: backend.hasComparison
                                  ? win.formatRatio(backend.btcInXbt, 2, translator.language) + " XBT"
                                  : "—"
                            color: theme.foreground
                            font.pixelSize: 15
                            font.bold: true
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                        color: win.borderColor
                        opacity: 0.6
                    }

                    ColumnLayout {
                        spacing: 2
                        Label {
                            text: qsTr("XBT 24h Volume")
                            color: win.mutedColor
                            font.pixelSize: 12
                        }
                        Label {
                            objectName: "xbtVolumeLabel"
                            text: backend.xbtLoaded && backend.xbtHasVolume24h
                                  ? win.formatMoney(backend.xbtVolume24h, 0, backend.currencySymbol, translator.language)
                                  : "—"
                            color: theme.foreground
                            font.pixelSize: 15
                            font.bold: true
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Rectangle {
                        visible: backend.currency === backend.localCurrency
                        radius: Math.min(4, theme.radius)
                        color: Qt.alpha(theme.accent, 0.16)
                        implicitWidth: localTag.implicitWidth + 14
                        implicitHeight: localTag.implicitHeight + 6

                        Label {
                            id: localTag
                            anchors.centerIn: parent
                            text: qsTr("Local")
                            color: theme.accent
                            font.pixelSize: 12
                            font.bold: true
                        }
                    }
                }
            }

            // Footer: update timestamp, auto-refresh schedule, shortcuts hint.
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Label {
                    text: backend.hasLastUpdated
                          ? qsTr("Updated %1").arg(win.formatTime(backend.lastUpdated, translator.language))
                          : qsTr("Waiting for prices…")
                    color: win.mutedColor
                    font.pixelSize: 12
                }

                Label {
                    text: "·"
                    color: win.mutedColor
                    font.pixelSize: 12
                }

                Label {
                    text: backend.autoRefresh
                          ? qsTr("Auto-refresh every %Ln seconds", "", backend.refreshIntervalSeconds)
                          : qsTr("Auto-refresh paused")
                    color: win.mutedColor
                    font.pixelSize: 12
                    Layout.fillWidth: true
                    horizontalAlignment: win.textAlign
                    elide: Text.ElideRight
                }

                Label {
                    text: qsTr("Press ? for shortcuts")
                    color: win.mutedColor
                    font.pixelSize: 12
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: help.open()
                    }
                }
            }
        }
    }

    Popup {
        id: currencyPopup
        objectName: "currencyPopup"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 20
        width: 340
        height: 400
        background: Rectangle {
            color: theme.background
            border.color: win.borderColor
            radius: theme.radius
        }
        onOpened: currencyList.forceActiveFocus()

        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Choose currency")
                font.pixelSize: 17
                font.bold: true
                color: theme.foreground
            }

            ListView {
                id: currencyList
                objectName: "currencyList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: backend.currencies
                keyNavigationEnabled: true

                Keys.onReturnPressed: {
                    if (currentIndex >= 0 && currentIndex < backend.currencies.length) {
                        backend.selectCurrency(backend.currencies[currentIndex])
                        currencyPopup.close()
                    }
                }
                Keys.onEnterPressed: {
                    if (currentIndex >= 0 && currentIndex < backend.currencies.length) {
                        backend.selectCurrency(backend.currencies[currentIndex])
                        currencyPopup.close()
                    }
                }

                delegate: Rectangle {
                    required property int index
                    required property string modelData
                    readonly property bool isSelected: modelData === backend.currency
                    readonly property bool isLocal: modelData === backend.localCurrency

                    width: ListView.view.width
                    height: 40
                    radius: Math.min(4, theme.radius)
                    color: ListView.isCurrentItem
                           ? (theme.colors.selection || win.surfaceColor)
                           : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 10

                        Label {
                            text: modelData
                            font.pixelSize: 14
                            font.bold: isSelected
                            color: isSelected ? theme.accent : theme.foreground
                        }

                        Label {
                            visible: isLocal
                            text: qsTr("Local")
                            font.pixelSize: 11
                            color: theme.accent
                        }

                        Item { Layout.fillWidth: true }

                        Label {
                            text: backend.symbolForCurrency(modelData)
                            font.pixelSize: 13
                            color: win.mutedColor
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            backend.selectCurrency(modelData)
                            currencyPopup.close()
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: win.borderColor
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "Space / R", action: qsTr("Refresh prices") },
                    { keys: "C", action: qsTr("Choose currency") },
                    { keys: "[ / ]", action: qsTr("Previous or next currency") },
                    { keys: "P", action: qsTr("Pause or resume live updates") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 84
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label {
                        text: modelData.action
                        color: theme.foreground
                    }
                }
            }
        }
    }
}
