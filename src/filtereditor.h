#pragma once

#include <QDialog>
#include <QWidget>

#include <functional>

#include "filefilter.h"

class QLabel;
class QMenu;
class QPushButton;
class QScrollArea;
class QSettings;
class QToolButton;
class QVBoxLayout;

namespace FilterEditorParts {
class GroupRow;
}

// The rule builder (FILT-06): a list of rules to fill in, with groups of
// rules inside it, and the filters saved by name.
class FilterEditor : public QWidget {
    Q_OBJECT

public:
    // Without settings there are no saved filters.
    explicit FilterEditor(QSettings *settings, QWidget *parent = nullptr);

    FileFilter filter() const;
    void setFilter(const FileFilter &filter);
    // What's wrong with what's typed so far, or empty.
    QString error() const;
    // The keyboard goes to the first rule.
    void focusFirst();

    QStringList savedNames() const;
    // Both are refused, with the reason, rather than leave a saved filter
    // that can't work.
    bool saveAs(const QString &name, QString *error = nullptr);
    bool removeSaved(const QString &name, QString *error = nullptr);
    bool loadSaved(const QString &name);
    bool exportTo(const QString &path, QString *error = nullptr) const;
    bool importFrom(const QString &path, QString *error = nullptr);

signals:
    void changed();

protected:
    void changeEvent(QEvent *event) override;

private:
    void fillMenu();
    void askToSave();
    void complain(const QString &message);
    void retranslate();

    QSettings *m_settings;
    QToolButton *m_saved;
    QLabel *m_name;
    QMenu *m_menu;
    QScrollArea *m_scroll;
    FilterEditorParts::GroupRow *m_root = nullptr;
    // The saved filter last opened or saved here, offered as the name.
    QString m_current;
};

// A window with the editor in it, for choosing the rules of something.
class FilterDialog : public QDialog {
    Q_OBJECT

public:
    FilterDialog(const FileFilter &filter, QSettings *settings, QWidget *parent = nullptr);
    FileFilter filter() const;
    FilterEditor *editor() const { return m_editor; }

protected:
    // Under the rules, for what a window adds to them.
    QVBoxLayout *optionsLayout() const { return m_options; }
    // Under that, where mistakes in the rules are said; until the next change.
    void setMessage(const QString &message);
    // While it works, only Cancel does anything.
    void setWorking(bool working);
    QPushButton *okButton() const { return m_ok; }

private:
    void validate();

    FilterEditor *m_editor;
    QVBoxLayout *m_options;
    QLabel *m_error;
    QPushButton *m_ok;
};
