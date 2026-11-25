#pragma once

#include <QDateTime>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <functional>

// Fetches live Bitcoin (BTC via Coinbase) and Bitcoin Blake2b (XBT via xbt.live)
// prices against the user's local currency, pausing background updates when the
// window is inactive.
class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString currency READ currency NOTIFY currencyChanged)
    Q_PROPERTY(QString currencySymbol READ currencySymbol NOTIFY currencyChanged)
    Q_PROPERTY(int currencyDecimals READ currencyDecimals NOTIFY currencyChanged)
    Q_PROPERTY(QString localCurrency READ localCurrency CONSTANT)
    Q_PROPERTY(QStringList currencies READ currencies CONSTANT)

    Q_PROPERTY(bool btcLoaded READ btcLoaded NOTIFY btcChanged)
    Q_PROPERTY(double btcPrice READ btcPrice NOTIFY btcChanged)
    Q_PROPERTY(bool btcHasChange24h READ btcHasChange24h NOTIFY btcChanged)
    Q_PROPERTY(double btcChange24h READ btcChange24h NOTIFY btcChanged)
    Q_PROPERTY(bool btcHasRange24h READ btcHasRange24h NOTIFY btcChanged)
    Q_PROPERTY(double btcHigh24h READ btcHigh24h NOTIFY btcChanged)
    Q_PROPERTY(double btcLow24h READ btcLow24h NOTIFY btcChanged)
    Q_PROPERTY(bool btcConverted READ btcConverted NOTIFY btcChanged)
    Q_PROPERTY(QString btcErrorCode READ btcErrorCode NOTIFY btcChanged)
    Q_PROPERTY(QString btcErrorDetail READ btcErrorDetail NOTIFY btcChanged)

    Q_PROPERTY(bool xbtLoaded READ xbtLoaded NOTIFY xbtChanged)
    Q_PROPERTY(double xbtPrice READ xbtPrice NOTIFY xbtChanged)
    Q_PROPERTY(bool xbtHasChange24h READ xbtHasChange24h NOTIFY xbtChanged)
    Q_PROPERTY(double xbtChange24h READ xbtChange24h NOTIFY xbtChanged)
    Q_PROPERTY(bool xbtHasRange24h READ xbtHasRange24h NOTIFY xbtChanged)
    Q_PROPERTY(double xbtHigh24h READ xbtHigh24h NOTIFY xbtChanged)
    Q_PROPERTY(double xbtLow24h READ xbtLow24h NOTIFY xbtChanged)
    Q_PROPERTY(bool xbtHasBidAsk READ xbtHasBidAsk NOTIFY xbtChanged)
    Q_PROPERTY(double xbtBid READ xbtBid NOTIFY xbtChanged)
    Q_PROPERTY(double xbtAsk READ xbtAsk NOTIFY xbtChanged)
    Q_PROPERTY(bool xbtHasVolume24h READ xbtHasVolume24h NOTIFY xbtChanged)
    Q_PROPERTY(double xbtVolume24h READ xbtVolume24h NOTIFY xbtChanged)
    Q_PROPERTY(QString xbtSource READ xbtSource NOTIFY xbtChanged)
    Q_PROPERTY(bool xbtConverted READ xbtConverted NOTIFY xbtChanged)
    Q_PROPERTY(QString xbtErrorCode READ xbtErrorCode NOTIFY xbtChanged)
    Q_PROPERTY(QString xbtErrorDetail READ xbtErrorDetail NOTIFY xbtChanged)

    Q_PROPERTY(bool hasComparison READ hasComparison NOTIFY comparisonChanged)
    Q_PROPERTY(double xbtInBtc READ xbtInBtc NOTIFY comparisonChanged)
    Q_PROPERTY(double btcInXbt READ btcInXbt NOTIFY comparisonChanged)
    Q_PROPERTY(double satsPerUnit READ satsPerUnit NOTIFY comparisonChanged)

    Q_PROPERTY(bool refreshing READ refreshing NOTIFY stateChanged)
    Q_PROPERTY(bool autoRefresh READ autoRefresh NOTIFY stateChanged)
    Q_PROPERTY(bool windowActive READ windowActive NOTIFY stateChanged)
    Q_PROPERTY(int refreshIntervalSeconds READ refreshIntervalSeconds CONSTANT)
    Q_PROPERTY(bool hasLastUpdated READ hasLastUpdated NOTIFY stateChanged)
    Q_PROPERTY(QDateTime lastUpdated READ lastUpdated NOTIFY stateChanged)

public:
    using HttpCallback = std::function<void(const QByteArray &body, const QString &error)>;
    using HttpGet = std::function<void(const QUrl &url, HttpCallback callback)>;

    // Tests inject a fake HTTP getter and a fixed local currency so they never
    // depend on the network or the host's regional settings.
    explicit Backend(QObject *parent = nullptr, const QString &localCurrency = {},
                     HttpGet httpGet = {}, bool autoStart = true);

    static QString detectLocalCurrency(const QLocale &locale = QLocale::system());
    Q_INVOKABLE static QString symbolForCurrency(const QString &code);
    static int decimalsForCurrency(const QString &code);
    static bool isDirectCoinbaseExchangeCurrency(const QString &code);

    QString currency() const { return m_currency; }
    QString currencySymbol() const { return symbolForCurrency(m_currency); }
    int currencyDecimals() const { return decimalsForCurrency(m_currency); }
    QString localCurrency() const { return m_localCurrency; }
    QStringList currencies() const { return m_currencies; }

    bool btcLoaded() const { return m_btc.loaded; }
    double btcPrice() const { return m_btc.price; }
    bool btcHasChange24h() const { return m_btc.hasChange24h; }
    double btcChange24h() const { return m_btc.change24h; }
    bool btcHasRange24h() const { return m_btc.hasRange24h; }
    double btcHigh24h() const { return m_btc.high24h; }
    double btcLow24h() const { return m_btc.low24h; }
    bool btcConverted() const { return m_btc.converted; }
    QString btcErrorCode() const { return m_btc.errorCode; }
    QString btcErrorDetail() const { return m_btc.errorDetail; }

    bool xbtLoaded() const { return m_xbt.loaded; }
    double xbtPrice() const { return m_xbt.price; }
    bool xbtHasChange24h() const { return m_xbt.hasChange24h; }
    double xbtChange24h() const { return m_xbt.change24h; }
    bool xbtHasRange24h() const { return m_xbt.hasRange24h; }
    double xbtHigh24h() const { return m_xbt.high24h; }
    double xbtLow24h() const { return m_xbt.low24h; }
    bool xbtHasBidAsk() const { return m_xbt.hasBidAsk; }
    double xbtBid() const { return m_xbt.bid; }
    double xbtAsk() const { return m_xbt.ask; }
    bool xbtHasVolume24h() const { return m_xbt.hasVolume24h; }
    double xbtVolume24h() const { return m_xbt.volume24h; }
    QString xbtSource() const { return m_xbt.source; }
    bool xbtConverted() const { return m_xbt.converted; }
    QString xbtErrorCode() const { return m_xbt.errorCode; }
    QString xbtErrorDetail() const { return m_xbt.errorDetail; }

    bool hasComparison() const;
    double xbtInBtc() const;
    double btcInXbt() const;
    double satsPerUnit() const;

    bool refreshing() const { return m_pendingRequests > 0; }
    bool autoRefresh() const { return m_autoRefresh; }
    bool windowActive() const { return m_windowActive; }
    int refreshIntervalSeconds() const { return 15; }
    bool hasLastUpdated() const { return m_lastUpdated.isValid(); }
    QDateTime lastUpdated() const { return m_lastUpdated; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void selectCurrency(const QString &code);
    Q_INVOKABLE void cycleCurrency(int delta);
    Q_INVOKABLE void toggleAutoRefresh();
    Q_INVOKABLE void setWindowActive(bool active);

signals:
    void currencyChanged();
    void btcChanged();
    void xbtChanged();
    void comparisonChanged();
    void stateChanged();

private:
    struct Quote {
        bool loaded = false;
        double price = 0.0;
        bool hasChange24h = false;
        double change24h = 0.0;
        bool hasRange24h = false;
        double high24h = 0.0;
        double low24h = 0.0;
        bool hasBidAsk = false;
        double bid = 0.0;
        double ask = 0.0;
        bool hasVolume24h = false;
        double volume24h = 0.0;
        QString source;
        bool converted = false;
        QString errorCode;
        QString errorDetail;
    };

    void fetchUrl(const QUrl &url, int generation, std::function<void(const QByteArray &, const QString &)> onDone);
    void fetchBtc(int generation, const QString &currency);
    void fetchXbt(int generation, const QString &currency);
    void handleCoinbaseStats(int generation, const QByteArray &body, const QString &error);
    void handleCoinbaseSpot(int generation, const QByteArray &body, const QString &error);
    void handleXbtLive(int generation, const QByteArray &body, const QString &error, double fxRate, bool converted);
    void completeRequest(int generation, bool updatedQuote);
    void syncTimer();

    QString m_localCurrency;
    QString m_currency;
    QStringList m_currencies;

    Quote m_btc;
    Quote m_xbt;

    QNetworkAccessManager m_network;
    HttpGet m_httpGet;
    QTimer m_timer;

    int m_generation = 0;
    int m_pendingRequests = 0;
    bool m_autoRefresh = true;
    bool m_windowActive = true;
    QDateTime m_lastUpdated;
};
