#include "desktop/session.hpp"
#include "core/configfile.hpp"

#include <QAction>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontDialog>
#include <QFormLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTextCodec>

namespace textscope {
void Session::applyPreferences() {
    auto *view = window_->logView();
    view->setTextFont(preferences_.font);
    view->setZoom(preferences_.zoom);
    view->setTabWidth(preferences_.tabWidth);
    view->setMarkerVisibility(preferences_.markerVisibility);
    view->setLineNumbers(preferences_.lineNumbers);
    view->setFilterTooltips(preferences_.tooltips);
    QPalette palette = view->palette();
    palette.setColor(QPalette::Base, preferences_.windowColor);
    palette.setColor(QPalette::Text, preferences_.textColor);
    palette.setColor(QPalette::Highlight, preferences_.selectionColor);
    palette.setColor(QPalette::HighlightedText, preferences_.selectionTextColor);
    view->setPalette(palette);
    window_->filterView()->setPalette(palette);
    if (auto *a = action("line-numbers"))
        a->setChecked(preferences_.lineNumbers);
    if (auto *a = action("filter-tooltips"))
        a->setChecked(preferences_.tooltips);
    view->viewport()->update();
    updateStatus();
}

void Session::chooseEncoding() {
    QStringList encodings{"System Default", "UTF-8",        "UTF-16LE",
                          "UTF-16BE",       "Windows-1252", "GB18030"};
    for (const auto &encoding : QTextCodec::availableCodecs()) {
        const auto name = QString::fromLatin1(encoding);
        if (!encodings.contains(name))
            encodings.append(name);
    }
    bool ok = false;
    const auto selected = QInputDialog::getItem(
        window_, "View Encoding",
        "BOM takes precedence. Changing this setting reloads the current file.", encodings,
        qMax(0, encodings.indexOf(QString::fromLatin1(preferences_.encoding))), false, &ok);
    if (!ok)
        return;
    preferences_.encoding =
        selected == "System Default" ? QTextCodec::codecForLocale()->name() : selected.toLatin1();
    if (!sourcePath_.isEmpty())
        open(sourcePath_);
    else if (snapshot_)
        QMessageBox::information(window_, "Encoding", "Clipboard text is already Unicode.");
}

void Session::editPreferences() {
    QDialog dialog(window_);
    dialog.setWindowTitle("Preferences");
    auto working = preferences_;
    auto *form = new QFormLayout(&dialog);
    auto *fontButton = new QPushButton(working.font.family());
    connect(fontButton, &QPushButton::clicked, &dialog, [&] {
        bool ok = false;
        auto selected = QFontDialog::getFont(&ok, working.font, &dialog);
        if (ok) {
            working.font = selected;
            fontButton->setText(selected.family());
        }
    });
    form->addRow("Font:", fontButton);
    auto *tabs = new QSpinBox;
    tabs->setRange(1, 32);
    tabs->setValue(working.tabWidth);
    form->addRow("Tab width:", tabs);
    auto *encoding = new QComboBox;
    for (const auto &name : QTextCodec::availableCodecs())
        encoding->addItem(QString::fromLatin1(name));
    encoding->setCurrentText(QString::fromLatin1(working.encoding));
    form->addRow("Default encoding:", encoding);
    auto checkbox = [form](const QString &label, bool initial) {
        auto *box = new QCheckBox;
        box->setChecked(initial);
        form->addRow(label, box);
        return box;
    };
    auto *copyNumbers = checkbox("Copy line numbers:", working.copyLineNumbers);
    auto *replacement = checkbox("Confirm replacing text:", working.confirmReplacement);
    auto *remember = checkbox("Remember column/dock layout:", working.rememberLayout);
    auto *fullTitle = checkbox("Full path in title:", working.fullPathTitle);
    auto *toggleDirty =
        checkbox("Mark enabled/reordered filters changed:", working.markToggleChanges);
    const auto colorButton = [&](const QString &label, QColor &value) {
        auto *button = new QPushButton(value.name());
        connect(button, &QPushButton::clicked, &dialog, [&value, button, &dialog] {
            const auto selected = QColorDialog::getColor(value, &dialog);
            if (selected.isValid()) {
                value = selected;
                button->setText(value.name());
            }
        });
        form->addRow(label, button);
    };
    colorButton("Text color:", working.textColor);
    colorButton("Background:", working.windowColor);
    colorButton("Selection:", working.selectionColor);
    colorButton("Selected text:", working.selectionTextColor);
    auto *importButton = new QPushButton("Import XML...");
    auto *exportButton = new QPushButton("Export XML...");
    form->addRow(importButton, exportButton);
    connect(importButton, &QPushButton::clicked, &dialog, [&] {
        const auto path =
            QFileDialog::getOpenFileName(&dialog, "Import Preferences", {}, "XML (*.xml)");
        if (path.isEmpty())
            return;
        try {
            working = readPreferences(readSmallFile(path), working);
            tabs->setValue(working.tabWidth);
            encoding->setCurrentText(QString::fromLatin1(working.encoding));
            fontButton->setText(working.font.family());
            copyNumbers->setChecked(working.copyLineNumbers);
            replacement->setChecked(working.confirmReplacement);
            remember->setChecked(working.rememberLayout);
            fullTitle->setChecked(working.fullPathTitle);
            toggleDirty->setChecked(working.markToggleChanges);
        } catch (const std::exception &error) {
            showError(QString::fromUtf8(error.what()));
        }
    });
    connect(exportButton, &QPushButton::clicked, &dialog, [&] {
        const auto path =
            QFileDialog::getSaveFileName(&dialog, "Export Preferences", {}, "XML (*.xml)");
        if (path.isEmpty())
            return;
        try {
            working.tabWidth = tabs->value();
            working.encoding = encoding->currentText().toLatin1();
            working.copyLineNumbers = copyNumbers->isChecked();
            working.confirmReplacement = replacement->isChecked();
            working.rememberLayout = remember->isChecked();
            working.fullPathTitle = fullTitle->isChecked();
            working.markToggleChanges = toggleDirty->isChecked();
            writeFileAtomically(path, writePreferences(working));
        } catch (const std::exception &error) {
            showError(QString::fromUtf8(error.what()));
        }
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    working.tabWidth = tabs->value();
    working.encoding = encoding->currentText().toLatin1();
    working.copyLineNumbers = copyNumbers->isChecked();
    working.confirmReplacement = replacement->isChecked();
    working.rememberLayout = remember->isChecked();
    working.fullPathTitle = fullTitle->isChecked();
    working.markToggleChanges = toggleDirty->isChecked();
    preferences_ = working;
    savePreferences(settings_, preferences_);
    applyPreferences();
}
}
