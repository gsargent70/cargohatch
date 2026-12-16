#pragma once

#include <QDialog>
#include <QList>
#include <QRegularExpression>
#include <QString>

#include <array>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
struct FileEntry;

// FILT-02: what a format leaves out of the list, by name and by attribute.
// Unlike the filter bar it's part of how a folder is set up, so it's only
// ever changed in its own window.
struct FormatFilter {
    // Wildcards separated by ";", or a regular expression for the whole
    // name, as in the global filters (FILT-03).
    struct Pattern {
        QString text;
        bool regex = false;
        bool operator==(const Pattern &o) const { return text == o.text && regex == o.regex; }
        bool operator!=(const Pattern &o) const { return !(*this == o); }
    };
    // With something in a "show" pattern, only what matches it shows; what
    // matches a "hide" pattern doesn't, even so.
    Pattern showFiles, hideFiles, showFolders, hideFolders;

    // For files; folders are only chosen by name.
    enum class Attribute { Link, ReadOnly, Executable, Empty, Count };
    enum class Want { Shown, Hidden, Only };
    std::array<Want, size_t(Attribute::Count)> attributes{};

    bool isActive() const { return !(*this == FormatFilter()); }
    bool operator==(const FormatFilter &o) const {
        return showFiles == o.showFiles && hideFiles == o.hideFiles && showFolders == o.showFolders &&
               hideFolders == o.hideFolders && attributes == o.attributes;
    }
    bool operator!=(const FormatFilter &o) const { return !(*this == o); }

    // For ViewFormat's text: the parts in use, each starting with a ";".
    QString toString() const;
    // Takes one part of that text; false if it isn't one of these.
    bool read(const QString &key, const QString &value);

    // Ready for use, its patterns compiled once. A broken pattern does
    // nothing, so a mistake hides nothing.
    class Matcher {
    public:
        Matcher() = default;
        explicit Matcher(const FormatFilter &filter);
        bool isActive() const { return m_active; }
        // Whether the item is left out: itself, or for being in a folder
        // that is (Flat View, and folders open in place).
        bool hides(const FileEntry &entry, bool inArchive) const;

    private:
        bool folderHidden(const QString &name, bool direct) const;

        bool m_active = false;
        std::array<Want, size_t(Attribute::Count)> m_attributes{};
        QList<QRegularExpression> m_showFiles, m_hideFiles, m_showFolders, m_hideFolders;
    };
};

// View → Folder Format → Filters….
class FormatFilterDialog : public QDialog {
    Q_OBJECT

public:
    explicit FormatFilterDialog(const FormatFilter &filter, QWidget *parent = nullptr);
    FormatFilter filter() const;

private:
    struct Row {
        QLineEdit *text;
        QCheckBox *regex;
        FormatFilter::Pattern pattern() const;
    };
    void validate();

    // Files to show and to hide, then folders.
    std::array<Row, 4> m_rows;
    std::array<QComboBox *, size_t(FormatFilter::Attribute::Count)> m_attributes;
    QLabel *m_note;
    QPushButton *m_ok;
};
