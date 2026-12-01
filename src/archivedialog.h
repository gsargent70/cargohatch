#pragma once

#include "fileops.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Create Archive (ARC-02): the new archive's name, type and compression, a
// password for a zip, and how the items go in. Create stays off while the
// name or the password has a problem.
class ArchiveDialog : public QDialog {
    Q_OBJECT

public:
    // `items` are the paths going in, `folder` where the archive is made;
    // `last` gives the choices made the time before.
    ArchiveDialog(const QStringList &items, const QString &folder, const ArchiveOptions &last,
                  QWidget *parent = nullptr);

    ArchiveOptions options() const;

    // "100 MB" and the like as bytes (KB, MB and GB counting in 1024s, as
    // 7-Zip does; MB if no unit is given); 0 if it isn't a size, or is
    // under 64 KB.
    static qint64 parseSize(const QString &text);
    static QString sizeText(qint64 bytes);
    // Whether 7-Zip is there to make parts and protected 7z archives;
    // looked up when the window opens, set by tests.
    void setSevenZipAvailable(bool available);

    // The choices worth keeping for next time: not the name or password.
    static ArchiveOptions load(class QSettings &settings);
    static void save(QSettings &settings, const ArchiveOptions &options);

    // For tests.
    QLineEdit *nameField() const { return m_name; }
    QComboBox *formatBox() const { return m_format; }
    QComboBox *levelBox() const { return m_level; }
    QLineEdit *passwordField() const { return m_password; }
    QLineEdit *verifyField() const { return m_verify; }
    QCheckBox *eachItemBox() const { return m_eachItem; }
    QCheckBox *withoutFolderBox() const { return m_withoutFolder; }
    QCheckBox *fullPathsBox() const { return m_fullPaths; }
    QCheckBox *dateBox() const { return m_date; }
    QCheckBox *hideNamesBox() const { return m_hideNames; }
    QCheckBox *splitBox() const { return m_split; }
    QComboBox *splitSizeBox() const { return m_splitSize; }
    QLabel *passwordNote() const { return m_passwordNote; }
    QPushButton *createButton() const { return m_create; }
    QLabel *problemLabel() const { return m_problem; }

private:
    void update();
    QString defaultName() const;

    QStringList m_items;
    QString m_folder;
    bool m_hasFolder = false;
    bool m_sevenZip = false;
    // The name is the one worked out, not one typed.
    bool m_nameIsDefault = true;
    QLineEdit *m_name;
    QLabel *m_extension;
    QComboBox *m_format;
    QComboBox *m_level;
    QLineEdit *m_password;
    QLineEdit *m_verify;
    QLabel *m_passwordNote;
    QCheckBox *m_hideNames;
    QCheckBox *m_split;
    QComboBox *m_splitSize;
    QCheckBox *m_eachItem;
    QCheckBox *m_withoutFolder;
    QCheckBox *m_fullPaths;
    QCheckBox *m_date;
    QLabel *m_problem;
    QPushButton *m_create;
};
