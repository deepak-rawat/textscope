#include "core/configfile.hpp"
#include "desktop/settings.hpp"
#include <QTemporaryDir>
#include <QFontDatabase>
#include <QtTest>

using namespace textscope;

class SettingsTest : public QObject {
    Q_OBJECT
private slots:
    void defaultAndSavedFonts() {
        QTemporaryDir directory;
        QSettings settings(directory.filePath("fonts.ini"), QSettings::IniFormat);
        const auto defaults = loadPreferences(settings);
#ifdef Q_OS_WIN
        QCOMPARE(defaults.font.pointSizeF(), 10.0);
        QCOMPARE(defaults.font.weight(), QFont::Medium);
        if (QFontDatabase::families().contains("Consolas"))
            QCOMPARE(defaults.font.family(), QString("Consolas"));
#else
        QCOMPARE(defaults.font, QFontDatabase::systemFont(QFontDatabase::FixedFont));
#endif
        QFont saved("monospace", 13, QFont::Light);
        settings.setValue("font", saved);
        QCOMPARE(loadPreferences(settings).font, saved);
    }
    void preferencesRoundTrip() {
        Preferences p;
        p.font = QFont("monospace", 13);
        p.encoding = "GB18030";
        p.tabWidth = 8;
        p.zoom = 150;
        p.copyLineNumbers = true;
        p.selectionColor = QColor("#abcdef");
        const auto bytes = writePreferences(p);
        QVERIFY(bytes.contains("<TextScope version=\"1\">"));
        QVERIFY(!bytes.contains("TextAnalysisTool.Qt"));
        const auto q = readPreferences(bytes, {});
        QCOMPARE(q.font, p.font);
        QCOMPARE(q.encoding, p.encoding);
        QCOMPARE(q.tabWidth, p.tabWidth);
        QCOMPARE(q.zoom, p.zoom);
        QCOMPARE(q.selectionColor, p.selectionColor);
        QVERIFY(q.copyLineNumbers);
        auto legacyBytes = bytes;
        legacyBytes.replace("TextScope", "TextAnalysisTool.Qt");
        const auto legacy = readPreferences(legacyBytes, {});
        QCOMPARE(legacy.font, p.font);
        QCOMPARE(legacy.encoding, p.encoding);
        QCOMPARE(legacy.zoom, p.zoom);
        QCOMPARE(legacy.tabWidth, p.tabWidth);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 readPreferences("<TextAnalysisTool.NET/>", {}));
        QVERIFY_THROWS_EXCEPTION(
            std::runtime_error,
            readPreferences("<TextScope><option name=\"TabSize\" value=\"0\"/></TextScope>", {}));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 readPreferences("<TextScope><option name=\"DefaultEncodingName\" "
                                                 "value=\"not-a-codec\"/></TextScope>",
                                                 {}));
    }
    void migratesLegacySettings() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath("textscope.ini");
        QSettings settings(path, QSettings::IniFormat);
        QSettings legacy(directory.filePath("legacy.ini"), QSettings::IniFormat);
        legacy.setValue("zoom", 150);
        legacy.setValue("patternHistory", QStringList{"ERROR", "WARNING"});
        legacy.setValue("layout/geometry", QByteArray("saved geometry"));
        legacy.sync();
        migrateLegacySettings(settings, legacy);
        QSettings restored(path, QSettings::IniFormat);
        QCOMPARE(restored.value("zoom").toInt(), 150);
        QCOMPARE(restored.value("patternHistory").toStringList(),
                 QStringList({"ERROR", "WARNING"}));
        QCOMPARE(restored.value("layout/geometry").toByteArray(), QByteArray("saved geometry"));
        settings.setValue("zoom", 125);
        legacy.setValue("newLegacyKey", true);
        migrateLegacySettings(settings, legacy);
        QCOMPARE(settings.value("zoom").toInt(), 125);
        QVERIFY(!settings.contains("newLegacyKey"));
        QCOMPARE(legacy.value("zoom").toInt(), 150);
    }
    void rejectsInvalidLegacySettings() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath("legacy.ini");
        writeFileAtomically(path, "[broken\n");
        QSettings settings(directory.filePath("textscope.ini"), QSettings::IniFormat);
        QSettings legacy(path, QSettings::IniFormat);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, migrateLegacySettings(settings, legacy));
    }
};

QTEST_MAIN(SettingsTest)
#include "settings_test.moc"
