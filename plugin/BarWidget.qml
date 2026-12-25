import QtQuick
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Model.js" as Model

BarWidget {
  id: root
  moduleName: "donaldevine.bitprice"
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  // The "currency" setting wins; otherwise the system's regional currency.
  readonly property string currency: Model.currencyCode(setting("currency", ""),
    Model.currencyCode(Qt.locale().currencySymbol(Locale.CurrencyIsoCode), "USD"))
  readonly property var symbols: ({ USD: "$", EUR: "€", GBP: "£", JPY: "¥" })

  // 0 means not loaded yet.
  property real btc: 0
  property real xbtInUsd: 0
  property real rate: 0
  property bool btcStale: false
  property bool xbtStale: false
  property bool paused: false
  readonly property real xbt: xbtInUsd * (currency === "USD" ? 1 : rate)

  function amount(price) {
    if (price <= 0) return "–"
    var symbol = symbols[currency] || currency + " "
    return symbol + Number(price).toLocaleString(Qt.locale(Commons.I18n.formatLocale), "f", Model.decimals(currency, price))
  }

  function refresh() {
    btcFetch.running = true
    xbtFetch.running = true
    if (currency !== "USD") rateFetch.running = true
  }

  onCurrencyChanged: { btc = 0; rate = 0; refresh() }
  Component.onCompleted: refresh()

  Timer {
    interval: 60000
    repeat: true
    running: !root.paused
    onTriggered: root.refresh()
  }

  component Fetch: Process {
    id: fetch
    property string url: ""
    signal done(string body)
    command: ["curl", "-fsS", "--proto", "=https", "--max-time", "10", "--max-filesize", "200000", url]
    stdout: StdioCollector { onStreamFinished: fetch.done(text) }
  }

  Fetch {
    id: btcFetch
    url: "https://api.coinbase.com/v2/prices/BTC-" + root.currency + "/spot"
    onDone: function(body) {
      var price = Model.btcPrice(body)
      root.btcStale = price === 0
      if (price > 0) root.btc = price
    }
  }

  Fetch {
    id: xbtFetch
    url: "https://xbt.live/api/price"
    onDone: function(body) {
      var price = Model.xbtUsd(body)
      root.xbtStale = price === 0
      if (price > 0) root.xbtInUsd = price
    }
  }

  Fetch {
    id: rateFetch
    url: "https://api.coinbase.com/v2/exchange-rates?currency=USD"
    onDone: function(body) {
      var value = Model.usdRate(body, root.currency)
      if (value > 0) root.rate = value
    }
  }

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: root.vertical
      ? "₿\n" + (root.btc > 0 ? Math.round(root.btc / 1000) + "k" : "–")
      : "BTC " + root.amount(root.btc) + "  XBT " + root.amount(root.xbt)
    dimmed: root.paused || root.btcStale || root.xbtStale
    tooltipText: strings.t(root.paused ? "paused" : (root.btcStale || root.xbtStale ? "stale" : "live"))
    onPressed: function(mouseButton) {
      if (mouseButton === Qt.RightButton) root.paused = !root.paused
      else root.refresh()
    }
  }
}
