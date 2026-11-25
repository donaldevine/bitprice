#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

Backend::HttpGet fakeMarket(int *requests = nullptr) {
    return [requests](const QUrl &url, Backend::HttpCallback callback) {
        if (requests)
            ++(*requests);
        const QString s = url.toString();
        if (s.endsWith("/products/BTC-USD/stats")) {
            callback(R"({"open":"59000.00","high":"60500.00","low":"58200.00","last":"60000.00"})", {});
        } else if (s.endsWith("/products/BTC-EUR/stats")) {
            callback(R"({"open":"54000.00","high":"55200.00","low":"53500.00","last":"55000.00"})", {});
        } else if (s.endsWith("/prices/BTC-DKK/spot")) {
            callback(R"({"data":{"amount":"408000.00","base":"BTC","currency":"DKK"}})", {});
        } else if (s == "https://xbt.live/api/price") {
            callback(R"({"price":225.00,"priceSource":"Neoxa XBT/USDC","stats24":{"high":236.10,"low":210.00,"changePct":1.25,"volUsd":675000.0},"venues":[{"venue":"NonKYC BTCB2/USDT","bid":222.50,"ask":223.50},{"venue":"Neoxa XBT/USDC","bid":224.80,"ask":226.20}]})", {});
        } else if (s.endsWith("exchange-rates?currency=USD")) {
            callback(R"({"data":{"currency":"USD","rates":{"DKK":"6.80","EUR":"0.90"}}})", {});
        } else {
            callback({}, QStringLiteral("404 Not Found"));
        }
    };
}

} // namespace

class BitpriceTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void detectsLocalCurrencyFromLocale() {
        QCOMPARE(Backend::detectLocalCurrency(QLocale(QLocale::English, QLocale::UnitedStates)), QString("USD"));
        QCOMPARE(Backend::detectLocalCurrency(QLocale(QLocale::German, QLocale::Germany)), QString("EUR"));
        QCOMPARE(Backend::detectLocalCurrency(QLocale(QLocale::English, QLocale::UnitedKingdom)), QString("GBP"));
        QCOMPARE(Backend::detectLocalCurrency(QLocale(QLocale::Danish, QLocale::Denmark)), QString("DKK"));
        QCOMPARE(Backend::detectLocalCurrency(QLocale(QLocale::Japanese, QLocale::Japan)), QString("JPY"));
    }

    void fetchesBtcAndXbtQuotesInUsd() {
        Backend backend(nullptr, "USD", fakeMarket(), false);
        backend.refresh();

        QVERIFY(backend.btcLoaded());
        QCOMPARE(backend.btcPrice(), 60000.0);
        QVERIFY(backend.btcHasChange24h());
        QVERIFY(qAbs(backend.btcChange24h() - ((60000.0 - 59000.0) / 59000.0 * 100.0)) < 0.001);
        QVERIFY(backend.btcHasRange24h());
        QCOMPARE(backend.btcHigh24h(), 60500.0);
        QCOMPARE(backend.btcLow24h(), 58200.0);
        QVERIFY(!backend.btcConverted());
        QVERIFY(backend.btcErrorCode().isEmpty());

        QVERIFY(backend.xbtLoaded());
        QCOMPARE(backend.xbtPrice(), 225.0);
        QVERIFY(backend.xbtHasChange24h());
        QCOMPARE(backend.xbtChange24h(), 1.25);
        QVERIFY(backend.xbtHasRange24h());
        QCOMPARE(backend.xbtHigh24h(), 236.10);
        QCOMPARE(backend.xbtLow24h(), 210.0);
        QVERIFY(backend.xbtHasBidAsk());
        QCOMPARE(backend.xbtBid(), 224.80);
        QCOMPARE(backend.xbtAsk(), 226.20);
        QVERIFY(backend.xbtHasVolume24h());
        QCOMPARE(backend.xbtVolume24h(), 675000.0);
        QCOMPARE(backend.xbtSource(), QString("Neoxa XBT/USDC"));
        QVERIFY(!backend.xbtConverted());
        QVERIFY(backend.xbtErrorCode().isEmpty());

        QVERIFY(backend.hasComparison());
        QVERIFY(qAbs(backend.xbtInBtc() - (225.0 / 60000.0)) < 0.000001);
        QVERIFY(qAbs(backend.btcInXbt() - (60000.0 / 225.0)) < 0.001);
        QVERIFY(qAbs(backend.satsPerUnit() - (100000000.0 / 60000.0)) < 0.01);
        QVERIFY(backend.hasLastUpdated());
        QVERIFY(!backend.refreshing());
    }

    void convertsXbtViaUsdForNonUsdCurrencies() {
        Backend backend(nullptr, "DKK", fakeMarket(), false);
        backend.refresh();

        QCOMPARE(backend.currency(), QString("DKK"));
        QCOMPARE(backend.currencySymbol(), QString("kr"));
        QVERIFY(backend.btcLoaded());
        QCOMPARE(backend.btcPrice(), 408000.0);
        QVERIFY(!backend.btcConverted());

        QVERIFY(backend.xbtLoaded());
        QVERIFY(backend.xbtConverted());
        QVERIFY(qAbs(backend.xbtPrice() - (225.0 * 6.80)) < 0.01);
        QVERIFY(qAbs(backend.xbtHigh24h() - (236.10 * 6.80)) < 0.01);
        QVERIFY(qAbs(backend.xbtBid() - (224.80 * 6.80)) < 0.01);
        QVERIFY(qAbs(backend.xbtVolume24h() - (675000.0 * 6.80)) < 0.01);
        QVERIFY(backend.hasComparison());
    }

    void ignoresStaleRepliesAfterCurrencySwitch() {
        QList<Backend::HttpCallback> pendingUsd;
        Backend::HttpGet httpGet = [&](const QUrl &url, Backend::HttpCallback callback) {
            if (url.toString().endsWith("/products/BTC-USD/stats")) {
                pendingUsd.append(std::move(callback));
            } else {
                fakeMarket()(url, std::move(callback));
            }
        };

        Backend backend(nullptr, "USD", httpGet, false);
        backend.refresh();
        QCOMPARE(pendingUsd.size(), 1);

        backend.selectCurrency("EUR");
        QCOMPARE(backend.currency(), QString("EUR"));
        QCOMPARE(backend.btcPrice(), 55000.0);
        QVERIFY(qAbs(backend.xbtPrice() - (225.0 * 0.90)) < 0.01);

        // Late USD reply arrives after switching to EUR and must be discarded.
        pendingUsd[0](R"({"open":"59000.00","high":"60500.00","low":"58200.00","last":"99999.00"})", {});
        QCOMPARE(backend.btcPrice(), 55000.0);
    }

    void reportsFeedErrorsIndependently() {
        Backend::HttpGet httpGet = [](const QUrl &url, Backend::HttpCallback callback) {
            if (url.toString().contains("coinbase")) {
                callback({}, QStringLiteral("Connection refused"));
            } else {
                callback(R"({"unexpected":true})", {});
            }
        };

        Backend backend(nullptr, "USD", httpGet, false);
        backend.refresh();

        QVERIFY(!backend.btcLoaded());
        QCOMPARE(backend.btcErrorCode(), QString("network"));
        QCOMPARE(backend.btcErrorDetail(), QString("Connection refused"));

        QVERIFY(!backend.xbtLoaded());
        QCOMPARE(backend.xbtErrorCode(), QString("parse"));
        QVERIFY(!backend.hasComparison());
    }

    void cyclesCurrenciesAndTogglesAutoRefresh() {
        int requests = 0;
        Backend backend(nullptr, "USD", fakeMarket(&requests), false);
        QCOMPARE(backend.currency(), QString("USD"));
        QVERIFY(backend.autoRefresh());

        backend.cycleCurrency(1);
        QCOMPARE(backend.currency(), QString("EUR"));
        backend.cycleCurrency(-1);
        QCOMPARE(backend.currency(), QString("USD"));

        backend.toggleAutoRefresh();
        QVERIFY(!backend.autoRefresh());
        backend.toggleAutoRefresh();
        QVERIFY(backend.autoRefresh());

        const int beforeInactive = requests;
        backend.setWindowActive(false);
        QVERIFY(!backend.windowActive());
        backend.setWindowActive(true);
        QVERIFY(backend.windowActive());
        QVERIFY(requests >= beforeInactive);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        int requests = 0;
        Backend backend(nullptr, "USD", fakeMarket(&requests), false);
        backend.refresh();

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *btcPrice = item(window->contentItem(), "btcPrice");
        auto *xbtPrice = item(window->contentItem(), "xbtPrice");
        auto *xbtInBtcLabel = item(window->contentItem(), "xbtInBtcLabel");
        auto *btcInXbtLabel = item(window->contentItem(), "btcInXbtLabel");
        auto *statusLabel = item(window->contentItem(), "statusLabel");
        QVERIFY(btcPrice && xbtPrice && xbtInBtcLabel && btcInXbtLabel && statusLabel);
        QCOMPARE(btcPrice->property("text").toString(), QString("$60,000.00"));
        QCOMPARE(xbtPrice->property("text").toString(), QString("$225.00"));
        QCOMPARE(xbtInBtcLabel->property("text").toString(), QString("0.003750 BTC"));
        QCOMPARE(btcInXbtLabel->property("text").toString(), QString("266.67 XBT"));
        QCOMPARE(statusLabel->property("text").toString(), QString("Live"));

        // The caption reads on the accent: black on the fallback yellow.
        auto *button = item(window->contentItem(), "refreshButton");
        QVERIFY(button);
        QCOMPARE(button->property("contentItem").value<QQuickItem *>()->property("color").value<QColor>(),
                 theme.accentForeground());

        // Space triggers a refresh; P pauses and resumes auto-refresh.
        const int beforeSpace = requests;
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(requests > beforeSpace);

        QTest::keyClick(window, 'p');
        QCOMPARE(statusLabel->property("text").toString(), QString("Paused"));
        QTest::keyClick(window, 'p');
        QCOMPARE(statusLabel->property("text").toString(), QString("Live"));

        // C opens the currency picker; Down + Return switches from USD to EUR.
        auto *currencyPopup = window->findChild<QObject *>("currencyPopup");
        QVERIFY(currencyPopup);
        QTest::keyClick(window, 'c');
        QTRY_VERIFY(currencyPopup->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!currencyPopup->property("visible").toBool());
        QCOMPARE(backend.currency(), QString("EUR"));
        QCOMPARE(btcPrice->property("text").toString(), QString("€55,000.00"));
        QCOMPARE(xbtPrice->property("text").toString(), QString("€202.50"));

        // ? opens and Escape closes the shortcuts overlay.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(BitpriceTests)
#include "bitprice_tests.moc"
