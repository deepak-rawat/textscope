#include "core/filterfile.hpp"
#include <QTemporaryDir>
#include <QtTest>

using namespace textscope;

class FilterFileTest : public QObject {
    Q_OBJECT
private slots:
    void legacyAttributes() {
        const auto file = readFilters(R"xml(
<TextAnalysisTool.NET version="2016-01-08" showOnlyFilteredLines="True" custom="retained">
<filters>
<filter enabled="y" excluding="n" description="errors" foreColor="ff0000"
 type="matches_text" case_sensitive="n" regex="n" text="ERROR &amp; warning" future="keep"/>
<filter enabled="n" excluding="y" type="marked" marker="8" backColor="abcdef"/>
</filters></TextAnalysisTool.NET>)xml");
        QCOMPARE(file.filters.size(), std::size_t(2));
        QVERIFY(file.filteredOnly);
        QCOMPARE(file.filters[0].pattern, QString("ERROR & warning"));
        QCOMPARE(file.filters[0].foreground, std::optional<QColor>(QColor("#ff0000")));
        QCOMPARE(file.filters[1].marker, 7);
        const auto restored = readFilters(writeFilters(file));
        QCOMPARE(restored.attributes["custom"], QString("retained"));
        QCOMPARE(restored.filters[0].extraAttributes["future"], QString("keep"));
        QCOMPARE(restored.filters[1].background, std::optional<QColor>(QColor("#abcdef")));
    }
    void rejectsInvalid() {
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, readFilters("<foo/>"));
        QVERIFY_THROWS_EXCEPTION(
            std::runtime_error, readFilters("<TextAnalysisTool.NET><filters><filter "
                                            "type=\"unknown\"/></filters></TextAnalysisTool.NET>"));
        QVERIFY_THROWS_EXCEPTION(
            std::runtime_error,
            readFilters("<TextAnalysisTool.NET><filters><filter type=\"marked\" "
                        "marker=\"9\"/></filters></TextAnalysisTool.NET>"));
        QVERIFY_THROWS_EXCEPTION(
            std::runtime_error,
            readFilters("<TextAnalysisTool.NET><filters><filter type=\"matches_text\" "
                        "enabled=\"maybe\"/></filters></TextAnalysisTool.NET>"));
        QVERIFY_THROWS_EXCEPTION(
            std::runtime_error,
            readFilters("<TextAnalysisTool.NET><filters><filter type=\"matches_text\" regex=\"y\" "
                        "text=\"[\"/></filters></TextAnalysisTool.NET>"));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 readFilters("<TextAnalysisTool.NET><filters>"));
    }
    void savesTransactionally() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        FilterFile file;
        Filter filter;
        filter.pattern = "test";
        file.filters.push_back(filter);
        const auto path = directory.filePath("filters.tat");
        saveFilters(path, file);
        QCOMPARE(loadFilters(path).filters[0].pattern, QString("test"));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 saveFilters(directory.filePath("missing/filters.tat"), file));
        QCOMPARE(loadFilters(path).filters[0].pattern, QString("test"));
    }
};

QTEST_GUILESS_MAIN(FilterFileTest)
#include "filterfile_test.moc"
