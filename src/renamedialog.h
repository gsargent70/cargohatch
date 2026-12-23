#pragma once

#include "batchrename.h"

#include <QDialog>
#include <QMap>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QFormLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QToolButton;
class QSpinBox;
class QTimer;
class QTreeWidget;

// Rename Several (REN-03, REN-04, REN-05, REN-06, REN-09, REN-10): find and
// replace in the selected names by text, wildcards or a regular expression,
// work them out with a script, or take them from a list; number them and
// change their capitalisation, with a preview of every new name that
// updates as the choices change. Choices can be kept as presets, and the
// last few come back from the Presets menu. Rename stays off while nothing
// would change or a new name has a problem.
class RenameDialog : public QDialog {
    Q_OBJECT

public:
    // `items` are the names to rename and whether each is a folder; `others`
    // the rest of the folder's names.
    RenameDialog(const BatchRename &rules, const QList<QPair<QString, bool>> &items, const QSet<QString> &others,
                 QWidget *parent = nullptr);

    // Where the items are, for the codes that say something of a file
    // (REN-07); without it, as in an archive, there are none of those.
    void setFolder(const QString &folder);

    BatchRename rules() const;
    // Sets every choice but the list of names.
    void loadRules(const BatchRename &rules);
    QList<BatchRename::Item> plan() const { return m_plan; }

    // The presets by name, and the recent choices, newest first, for the
    // Presets menu. Saving or deleting a preset changes presets().
    void setPresets(const QMap<QString, BatchRename> &presets) { m_presets = presets; }
    QMap<QString, BatchRename> presets() const { return m_presets; }
    void setRecent(const QList<BatchRename> &recent) { m_recent = recent; }
    void savePreset(const QString &name);
    void deletePreset(const QString &name);

    // For tests.
    QLineEdit *findField() const { return m_find; }
    QLineEdit *replaceField() const { return m_replace; }
    QTreeWidget *previewList() const { return m_preview; }
    QComboBox *modeBox() const { return m_mode; }
    QPlainTextEdit *scriptField() const { return m_script; }
    QPlainTextEdit *listField() const { return m_list; }
    QSpinBox *numberFromBox() const { return m_numberFrom; }
    QSpinBox *numberStepBox() const { return m_numberStep; }
    QCheckBox *numberClashesBox() const { return m_numberClashes; }
    QMenu *presetsMenu() const { return m_presetsMenu; }
    // Fills the list of names from the clipboard, one per line.
    void pasteNames();
    // Works out the preview now, rather than once typing pauses.
    void refresh() { updatePreview(); }
    QMenu *codesMenu() const { return m_codesMenu; }
    bool isReading() const { return m_reading; }
    QString summary() const;
    bool canRename() const;

    static QString modeTitle(BatchRename::Mode mode);
    static QString caseTitle(BatchRename::Case how);
    static QString extensionCaseTitle(BatchRename::ExtensionCase how);
    // A short line for the rules in the Recent menu.
    static QString describe(const BatchRename &rules);

private:
    void updatePreview();
    void updateMode();
    void fillPresetsMenu();
    // Reads what the codes in Replace need, if that isn't known yet; false
    // while they can't be filled in.
    bool haveDetails(const BatchRename &rules);

    QList<QPair<QString, bool>> m_items;
    QSet<QString> m_others;
    QList<BatchRename::Item> m_plan;
    QString m_error;
    QString m_folder;
    QHash<QString, NameCodes::Values> m_details;
    QStringList m_known;
    bool m_reading = false;
    QToolButton *m_insert;
    QHBoxLayout *m_replaceRow;
    QMenu *m_codesMenu;
    QMap<QString, BatchRename> m_presets;
    QList<BatchRename> m_recent;
    bool m_loading = false;
    QFormLayout *m_form;
    QComboBox *m_mode;
    QLineEdit *m_find;
    QLineEdit *m_replace;
    QWidget *m_numbering;
    QSpinBox *m_numberFrom;
    QSpinBox *m_numberStep;
    QPlainTextEdit *m_script;
    QLabel *m_scriptHelp;
    QPlainTextEdit *m_list;
    QWidget *m_listHelp;
    QCheckBox *m_matchCase;
    QCheckBox *m_ignoreExtension;
    QComboBox *m_case;
    QComboBox *m_extensionCase;
    QCheckBox *m_applyWithoutMatch;
    QCheckBox *m_numberClashes;
    QTimer *m_typingPause;
    QTreeWidget *m_preview;
    QLabel *m_summary;
    QPushButton *m_presetsButton;
    QMenu *m_presetsMenu;
    QDialogButtonBox *m_buttons;
};
