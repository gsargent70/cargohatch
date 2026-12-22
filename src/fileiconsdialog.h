#pragma once

#include <QDialog>

#include "fileicons.h"

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;

// Icons for Kinds of Files (FTYP-05): which kinds get an icon of the user's
// own, and which icon.
class FileIconsDialog : public QDialog {
    Q_OBJECT

public:
    // Opens at the row for `kind` (".d64", or a file type's name), added if
    // there is none.
    FileIconsDialog(const QList<FileIcons::Rule> &rules, const QString &kind, QWidget *parent = nullptr);
    // Those with both a kind and an icon.
    QList<FileIcons::Rule> rules() const;

    // Gives the current row an icon (FileIcons::Rule::icon).
    void setIcon(const QString &icon);
    // Gives it a picture from a file; false, with the reason shown, if it
    // can't be used.
    bool setPicture(const QString &path);

private:
    QListWidgetItem *addRow(const FileIcons::Rule &rule);
    void addKind();
    void removeKind();
    void show();
    void chooseThemed();
    void choosePicture();

    QListWidget *m_list;
    QLineEdit *m_kind;
    QLabel *m_preview;
    QLabel *m_note;
    QPushButton *m_themed;
    QPushButton *m_picture;
    QPushButton *m_remove;
};

// One of the icon theme's icons for files, drives and places.
class ThemeIconDialog : public QDialog {
    Q_OBJECT

public:
    explicit ThemeIconDialog(QWidget *parent = nullptr);
    QString chosen() const;

private:
    void narrow(const QString &text);

    QListWidget *m_list;
    QPushButton *m_ok;
};
