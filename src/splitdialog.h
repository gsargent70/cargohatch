#pragma once

#include <QDialog>
#include <QStringList>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSettings;
class QSpinBox;

// FCMD-07: how big the parts of a file are.
class SplitDialog : public QDialog {
    Q_OBJECT

public:
    SplitDialog(const QString &file, qint64 size, QSettings *settings, QWidget *parent = nullptr);

    qint64 partBytes() const;
    // For the next time.
    void remember(QSettings &settings) const;

    QComboBox *sizeBox() const { return m_size; }
    QDoubleSpinBox *megabytesField() const { return m_megabytes; }
    QSpinBox *partsField() const { return m_parts; }
    QLabel *exampleLabel() const { return m_example; }
    QPushButton *splitButton() const { return m_split; }

private:
    void update();

    QString m_name;
    qint64 m_bytes;
    QComboBox *m_size;
    QDoubleSpinBox *m_megabytes;
    QSpinBox *m_parts;
    QLabel *m_example;
    QPushButton *m_split;
};

// FCMD-08: the order files are put together in, and what they become.
class JoinDialog : public QDialog {
    Q_OBJECT

public:
    explicit JoinDialog(const QStringList &files, QWidget *parent = nullptr);

    QStringList files() const;
    QString name() const;

    QListWidget *list() const { return m_list; }
    QLineEdit *nameField() const { return m_name; }
    QLabel *noteLabel() const { return m_note; }
    QPushButton *joinButton() const { return m_join; }
    // Moves the one chosen up (-1) or down (1).
    void move(int by);

private:
    void update();

    QListWidget *m_list;
    QLineEdit *m_name;
    QLabel *m_note;
    QPushButton *m_up, *m_down, *m_join;
};
