#include "backend.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <cmath>
#include <memory>

namespace {

const QStringList &defaultCurrencies() {
    static const QStringList list{
        "USD", "EUR", "GBP", "CAD", "AUD", "CHF", "JPY", "DKK", "SEK", "NOK",
        "PLN", "BRL", "INR", "MXN", "SGD", "HKD", "NZD", "ZAR", "KRW",
    };
    return list;
}

bool parseDouble(const QJsonValue &value, double *out) {
    if (value.isDouble()) {
        const double v = value.toDouble();
        if (std::isfinite(v)) {
            *out = v;
            return true;
        }
        return false;
    }
    if (value.isString()) {
        bool ok = false;
        const double v = value.toString().toDouble(&ok);
        if (ok && std::isfinite(v)) {
            *out = v;
            return true;
        }
    }
    return false;
}

QString normalizeCurrency(const QString &code) {
    const QString upper = code.trimmed().toUpper();
    static const QRegularExpression valid("^[A-Z]{3}$");
    return valid.match(upper).hasMatch() ? upper : QString();
}

} // namespace

Backend::Backend(QObject *parent, const QString &localCurrency, HttpGet httpGet, bool autoStart)
    : QObject(parent),
      m_localCurrency(normalizeCurrency(localCurrency)),
      m_currencies(defaultCurrencies()),
      m_httpGet(std::move(httpGet)) {
    if (m_localCurrency.isEmpty())
        m_localCurrency = detectLocalCurrency();
    if (!m_currencies.contains(m_localCurrency))
        m_currencies.prepend(m_localCurrency);
    m_currency = m_localCurrency;

    if (!m_httpGet) {
        m_httpGet = [this](const QUrl &url, HttpCallback callback) {
            QNetworkRequest request(url);
            request.setHeader(QNetworkRequest::UserAgentHeader, "bitprice/0.1.0");
            request.setTransferTimeout(10000);
            QNetworkReply *reply = m_network.get(request);
            connect(reply, &QNetworkReply::finished, this, [reply, callback = std::move(callback)]() mutable {
                const QByteArray body = reply->readAll();
                QString error;
                if (reply->error() != QNetworkReply::NoError)
                    error = reply->errorString();
                reply->deleteLater();
                callback(body, error);
            });
        };
    }

    m_timer.setInterval(refreshIntervalSeconds() * 1000);
    connect(&m_timer, &QTimer::timeout, this, &Backend::refresh);
    syncTimer();

    if (autoStart)
        QTimer::singleShot(0, this, &Backend::refresh);
}

QString Backend::detectLocalCurrency(const QLocale &locale) {
    const QString iso = normalizeCurrency(locale.currencySymbol(QLocale::CurrencyIsoCode));
    return iso.isEmpty() ? QString("USD") : iso;
}

QString Backend::symbolForCurrency(const QString &code) {
    static const QHash<QString, QString> symbols{
        {"USD", "$"},   {"EUR", "€"},   {"GBP", "£"},   {"CAD", "CA$"}, {"AUD", "A$"},
        {"CHF", "CHF"}, {"JPY", "¥"},   {"DKK", "kr"},  {"SEK", "kr"},  {"NOK", "kr"},
        {"PLN", "zł"},  {"BRL", "R$"},  {"INR", "₹"},   {"MXN", "MX$"}, {"SGD", "S$"},
        {"HKD", "HK$"}, {"NZD", "NZ$"}, {"ZAR", "R"},   {"KRW", "₩"},
    };
    return symbols.value(code, code);
}

int Backend::decimalsForCurrency(const QString &code) {
    return (code == "JPY" || code == "KRW") ? 0 : 2;
}

bool Backend::isDirectCoinbaseExchangeCurrency(const QString &code) {
    return code == "USD" || code == "EUR" || code == "GBP";
}

bool Backend::hasComparison() const {
    return m_btc.loaded && m_xbt.loaded && m_btc.price > 0.0 && m_xbt.price > 0.0;
}

double Backend::xbtInBtc() const {
    return hasComparison() ? (m_xbt.price / m_btc.price) : 0.0;
}

double Backend::btcInXbt() const {
    return hasComparison() ? (m_btc.price / m_xbt.price) : 0.0;
}

double Backend::satsPerUnit() const {
    return (m_btc.loaded && m_btc.price > 0.0) ? (100000000.0 / m_btc.price) : 0.0;
}

void Backend::refresh() {
    ++m_generation;
    m_pendingRequests = 0;
    const int generation = m_generation;
    const QString currency = m_currency;

    fetchBtc(generation, currency);
    fetchXbt(generation, currency);
    emit stateChanged();
}

void Backend::selectCurrency(const QString &code) {
    const QString normalized = normalizeCurrency(code);
    if (normalized.isEmpty() || normalized == m_currency)
        return;
    if (!m_currencies.contains(normalized))
        m_currencies.append(normalized);

    m_currency = normalized;
    m_btc = Quote{};
    m_xbt = Quote{};
    m_lastUpdated = QDateTime{};
    emit currencyChanged();
    emit btcChanged();
    emit xbtChanged();
    emit comparisonChanged();
    refresh();
}

void Backend::cycleCurrency(int delta) {
    if (m_currencies.isEmpty())
        return;
    const int current = std::max(0, static_cast<int>(m_currencies.indexOf(m_currency)));
    const int count = static_cast<int>(m_currencies.size());
    const int next = ((current + delta) % count + count) % count;
    selectCurrency(m_currencies.at(next));
}

void Backend::toggleAutoRefresh() {
    m_autoRefresh = !m_autoRefresh;
    syncTimer();
    emit stateChanged();
}

void Backend::setWindowActive(bool active) {
    if (m_windowActive == active)
        return;
    m_windowActive = active;
    syncTimer();
    emit stateChanged();

    // Refresh right away when returning to the window if the cached quotes are stale.
    if (m_windowActive && m_autoRefresh
        && (!m_lastUpdated.isValid() || m_lastUpdated.secsTo(QDateTime::currentDateTime()) >= refreshIntervalSeconds())) {
        refresh();
    }
}

void Backend::syncTimer() {
    if (m_autoRefresh && m_windowActive) {
        if (!m_timer.isActive())
            m_timer.start();
    } else {
        m_timer.stop();
    }
}

void Backend::fetchUrl(const QUrl &url, int generation,
                       std::function<void(const QByteArray &, const QString &)> onDone) {
    ++m_pendingRequests;
    QPointer<Backend> self(this);
    m_httpGet(url, [self, generation, onDone = std::move(onDone)](const QByteArray &body, const QString &error) {
        if (!self || generation != self->m_generation)
            return;
        onDone(body, error);
    });
}

void Backend::fetchBtc(int generation, const QString &currency) {
    if (isDirectCoinbaseExchangeCurrency(currency)) {
        const QUrl url(QStringLiteral("https://api.exchange.coinbase.com/products/BTC-%1/stats").arg(currency));
        fetchUrl(url, generation, [this, generation](const QByteArray &body, const QString &error) {
            handleCoinbaseStats(generation, body, error);
        });
    } else {
        const QUrl url(QStringLiteral("https://api.coinbase.com/v2/prices/BTC-%1/spot").arg(currency));
        fetchUrl(url, generation, [this, generation](const QByteArray &body, const QString &error) {
            handleCoinbaseSpot(generation, body, error);
        });
    }
}

void Backend::fetchXbt(int generation, const QString &currency) {
    const QUrl xbtUrl(QStringLiteral("https://xbt.live/api/price"));
    if (currency == "USD") {
        fetchUrl(xbtUrl, generation, [this, generation](const QByteArray &body, const QString &error) {
            handleXbtLive(generation, body, error, 1.0, false);
        });
        return;
    }

    // xbt.live prices Bitcoin Blake2b (XBT) in USD; convert into the selected
    // local currency with Coinbase's live USD exchange rate.
    struct ConvertedState {
        bool havePrice = false;
        bool haveFx = false;
        QByteArray priceBody;
        QString priceError;
        double fxRate = 0.0;
        QString fxError;
    };
    auto state = std::make_shared<ConvertedState>();

    auto finalize = [this, generation, state]() {
        if (!state->havePrice || !state->haveFx)
            return;
        if (!state->priceError.isEmpty()) {
            handleXbtLive(generation, {}, state->priceError, 1.0, true);
        } else if (!state->fxError.isEmpty() || state->fxRate <= 0.0) {
            m_xbt.errorCode = "network";
            m_xbt.errorDetail = state->fxError.isEmpty() ? QStringLiteral("Missing FX rate") : state->fxError;
            emit xbtChanged();
            completeRequest(generation, false);
        } else {
            handleXbtLive(generation, state->priceBody, {}, state->fxRate, true);
        }
    };

    fetchUrl(xbtUrl, generation, [this, generation, state, finalize](const QByteArray &body, const QString &error) {
        state->havePrice = true;
        state->priceBody = body;
        state->priceError = error;
        if (!state->haveFx) {
            completeRequest(generation, false);
        } else {
            finalize();
        }
    });

    const QUrl fxUrl(QStringLiteral("https://api.coinbase.com/v2/exchange-rates?currency=USD"));
    fetchUrl(fxUrl, generation, [this, generation, currency, state, finalize](const QByteArray &body, const QString &error) {
        state->haveFx = true;
        if (!error.isEmpty()) {
            state->fxError = error;
        } else {
            const QJsonObject rates = QJsonDocument::fromJson(body).object()
                                          .value("data").toObject()
                                          .value("rates").toObject();
            double rate = 0.0;
            if (parseDouble(rates.value(currency), &rate) && rate > 0.0)
                state->fxRate = rate;
            else
                state->fxError = QStringLiteral("Unavailable currency rate: %1").arg(currency);
        }
        if (!state->havePrice) {
            completeRequest(generation, false);
        } else {
            finalize();
        }
    });
}

void Backend::handleCoinbaseStats(int generation, const QByteArray &body, const QString &error) {
    if (!error.isEmpty()) {
        m_btc.errorCode = "network";
        m_btc.errorDetail = error;
        emit btcChanged();
        completeRequest(generation, false);
        return;
    }

    const QJsonObject obj = QJsonDocument::fromJson(body).object();
    double last = 0.0;
    if (!parseDouble(obj.value("last"), &last) || last <= 0.0) {
        m_btc.errorCode = "parse";
        m_btc.errorDetail = QStringLiteral("Unexpected Coinbase response");
        emit btcChanged();
        completeRequest(generation, false);
        return;
    }

    Quote q;
    q.loaded = true;
    q.price = last;
    q.converted = false;

    double open = 0.0;
    if (parseDouble(obj.value("open"), &open) && open > 0.0) {
        q.hasChange24h = true;
        q.change24h = ((last - open) / open) * 100.0;
    }
    double high = 0.0, low = 0.0;
    if (parseDouble(obj.value("high"), &high) && parseDouble(obj.value("low"), &low) && high > 0.0 && low > 0.0) {
        q.hasRange24h = true;
        q.high24h = high;
        q.low24h = low;
    }

    m_btc = q;
    emit btcChanged();
    emit comparisonChanged();
    completeRequest(generation, true);
}

void Backend::handleCoinbaseSpot(int generation, const QByteArray &body, const QString &error) {
    if (!error.isEmpty()) {
        m_btc.errorCode = "network";
        m_btc.errorDetail = error;
        emit btcChanged();
        completeRequest(generation, false);
        return;
    }

    const QJsonObject data = QJsonDocument::fromJson(body).object().value("data").toObject();
    double amount = 0.0;
    if (!parseDouble(data.value("amount"), &amount) || amount <= 0.0) {
        m_btc.errorCode = "parse";
        m_btc.errorDetail = QStringLiteral("Unexpected Coinbase response");
        emit btcChanged();
        completeRequest(generation, false);
        return;
    }

    Quote q;
    q.loaded = true;
    q.price = amount;
    q.converted = false;

    m_btc = q;
    emit btcChanged();
    emit comparisonChanged();
    completeRequest(generation, true);
}

void Backend::handleXbtLive(int generation, const QByteArray &body, const QString &error,
                            double fxRate, bool converted) {
    if (!error.isEmpty()) {
        m_xbt.errorCode = "network";
        m_xbt.errorDetail = error;
        emit xbtChanged();
        completeRequest(generation, false);
        return;
    }

    const QJsonObject root = QJsonDocument::fromJson(body).object();
    double priceUsd = 0.0;
    if (!parseDouble(root.value("price"), &priceUsd) || priceUsd <= 0.0) {
        m_xbt.errorCode = "parse";
        m_xbt.errorDetail = QStringLiteral("Unexpected xbt.live response");
        emit xbtChanged();
        completeRequest(generation, false);
        return;
    }

    Quote q;
    q.loaded = true;
    q.price = priceUsd * fxRate;
    q.converted = converted;
    q.source = root.value("priceSource").toString();

    const QJsonObject stats = root.value("stats24").toObject();
    double changePct = 0.0;
    if (parseDouble(stats.value("changePct"), &changePct)) {
        q.hasChange24h = true;
        q.change24h = changePct;
    }
    double high = 0.0, low = 0.0;
    if (parseDouble(stats.value("high"), &high) && parseDouble(stats.value("low"), &low)
        && high > 0.0 && low > 0.0) {
        q.hasRange24h = true;
        q.high24h = high * fxRate;
        q.low24h = low * fxRate;
    }
    double volUsd = 0.0;
    if (parseDouble(stats.value("volUsd"), &volUsd) && volUsd > 0.0) {
        q.hasVolume24h = true;
        q.volume24h = volUsd * fxRate;
    }

    // Prefer bid/ask from the primary priceSource venue, falling back to the
    // first venue that publishes both.
    const QJsonArray venues = root.value("venues").toArray();
    for (int pass = 0; pass < 2 && !q.hasBidAsk; ++pass) {
        for (const QJsonValue &entry : venues) {
            const QJsonObject venue = entry.toObject();
            if (pass == 0 && !q.source.isEmpty() && venue.value("venue").toString() != q.source)
                continue;
            double bid = 0.0, ask = 0.0;
            if (parseDouble(venue.value("bid"), &bid) && parseDouble(venue.value("ask"), &ask)
                && bid > 0.0 && ask > 0.0) {
                q.hasBidAsk = true;
                q.bid = bid * fxRate;
                q.ask = ask * fxRate;
                break;
            }
        }
    }

    m_xbt = q;
    emit xbtChanged();
    emit comparisonChanged();
    completeRequest(generation, true);
}

void Backend::completeRequest(int generation, bool updatedQuote) {
    if (generation != m_generation)
        return;
    if (m_pendingRequests > 0)
        --m_pendingRequests;
    if (updatedQuote)
        m_lastUpdated = QDateTime::currentDateTime();
    emit stateChanged();
}
