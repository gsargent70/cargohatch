#pragma once

#include "filetags.h"

#include <functional>

#include <QHash>
#include <QStringList>
#include <QUrl>
#include <QWidget>

class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;

// LST-10: the utility panel's Tags page: the tags of the selected music,
// pictures or PDFs, to change for one file or for several at once. It follows the selection, but
// keeps its files while there are changes not saved yet.
class TagsPanel : public QWidget {
    Q_OBJECT

public:
    explicit TagsPanel(QWidget *parent = nullptr);

    // The selected files. Those with no tags to change are passed over, and
    // so are other kinds than the first one's: they have other fields.
    void setFiles(const QStringList &paths);
    // Reads them again: Undo may have changed them.
    void reload();
    QStringList files() const { return m_files; }
    FileTags::Kind kind() const { return m_kind; }
    bool isChanged() const { return !m_touched.isEmpty(); }
    bool isBusy() const { return m_loading || m_saving; }
    // Saves the changes, on a worker thread; saved() follows.
    void save();
    // Asked before saving: true if nothing may be changed, having said so.
    void setRefuses(const std::function<bool()> &refuses) { m_refuses = refuses; }
    void revert();
    QLineEdit *field(const QString &id) const { return m_fields.value(id); }
    QString note() const;
    // VWR-13: the page of the map for the position shown; empty without one.
    QUrl mapPage() const;

    // Several values of a field in one line, such as two artists.
    static QString joined(const QStringList &values);
    static QStringList split(const QString &field, const QString &text);

signals:
    void loaded();
    // `files` were changed; `problems` says what couldn't be.
    void saved(const QStringList &files, const QStringList &problems);

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void load();
    void showFields(FileTags::Kind kind);
    void present();
    void updateButtons();
    void retranslate();

    // The selection, and the ones of it whose tags are shown.
    QStringList m_selected;
    QStringList m_files;
    QList<FileTags::Values> m_values;
    QString m_problem;
    FileTags::Kind m_kind = FileTags::Kind::None;
    // Files selected but not shown, of other kinds.
    int m_others = 0;
    // Those that couldn't be read.
    int m_unread = 0;
    // What each field showed when it was read, and the ones that show
    // something else now.
    QHash<QString, QString> m_shown;
    QStringList m_touched;
    bool m_loading = false;
    bool m_saving = false;
    // The selection has moved on since it was read.
    bool m_stale = false;
    int m_request = 0;
    QHash<QString, QLineEdit *> m_fields;
    QHash<QString, QLabel *> m_labels;
    QGridLayout *m_grid;
    QLabel *m_note;
    QPushButton *m_map, *m_save, *m_revert;
    std::function<bool()> m_refuses;
};
