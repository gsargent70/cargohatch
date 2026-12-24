#pragma once

#include "batchrename.h"
#include "renamescope.h"

#include <QDialog>
#include <QMap>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QFormLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QToolButton;
class QSpinBox;
class QTimer;
class QTreeWidget;
class PlaceEdit;

// Rename Several (REN-03, REN-04, REN-05, REN-06, REN-09, REN-10): find and
// replace in the selected names by text, wildcards or a regular expression,
// work them out with a script, or take them from a list; number them and
// change their capitalisation; take parts out, add and move them, replace
// from a table and change extensions (REN-15 to REN-20, REN-25); with a preview of every new name that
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
    // Also what's in sub-folders and beside the items is looked for there,
    // hidden files only when `hidden`.
    void setFolder(const QString &folder, bool hidden = false);
    // The items now chosen, and the other names around them (REN-08).
    QList<QPair<QString, bool>> items() const { return m_items; }
    QSet<QString> others() const { return m_others; }
    // Whether those are more than was given.
    bool hasOwnItems() const { return m_gathered; }

    // Every step (REN-11), the last with the others in `earlier`.
    BatchRename rules() const;
    // Another step after the one showing, with nothing chosen in it yet.
    void addStep();
    void removeStep();
    void moveStep(int by);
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

    // REN-18: the table of replacements, from and to a text file. They say
    // why, if they couldn't.
    QString loadTable(const QString &path);
    QString saveTable(const QString &path) const;

    // For tests.
    QTableWidget *replacementsTable() const { return m_table; }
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
    QCheckBox *insideBox() const { return m_inside; }
    QCheckBox *togetherBox() const { return m_together; }
    QComboBox *kindsBox() const { return m_kinds; }
    QListWidget *stepsList() const { return m_stepsList; }
    QMenu *codesMenu() const { return m_codesMenu; }
    bool isReading() const { return m_reading || m_gathering; }
    QString summary() const;
    bool canRename() const;

    static QString modeTitle(BatchRename::Mode mode);
    static QString caseTitle(BatchRename::Case how);
    static QString extensionCaseTitle(BatchRename::ExtensionCase how);
    static QString removeTitle(BatchRename::Remove what);
    static QString addTitle(BatchRename::Add what);
    static QString extensionChangeTitle(BatchRename::ExtensionChange how);
    // A short line for the rules in the Recent menu.
    static QString describe(const BatchRename &rules);

private:
    void updatePreview();
    void makeStepFields();
    void setRowLabel(QWidget *field, const QString &text);
    QList<BatchRename::Pair> table() const;
    void setTable(const QList<BatchRename::Pair> &table);
    // Always an empty row at the end, to type another in.
    void growTable();
    // REN-20: a file that would open in something else by its new name.
    QString openedElsewhere() const;
    void updateMode();
    // The choices showing, for one step.
    BatchRename fields() const;
    void showFields(const BatchRename &rules);
    void showStep(int index);
    void updateSteps();
    void fillPresetsMenu();
    // Reads what the codes in Replace need, if that isn't known yet; false
    // while they can't be filled in.
    bool haveDetails(const BatchRename &rules);
    // Finds the items again, after a choice of which ones.
    void gather();
    void chooseKinds();

    // As they were given, all that were found, and those of the kind chosen.
    const RenameScope::Items m_selected;
    RenameScope m_scope;
    QList<QPair<QString, bool>> m_items;
    QSet<QString> m_given;
    QSet<QString> m_others;
    QList<BatchRename::Item> m_plan;
    QString m_error;
    QString m_folder;
    QHash<QString, NameCodes::Values> m_details;
    QStringList m_known;
    bool m_reading = false;
    bool m_hidden = false;
    bool m_gathered = false;
    bool m_gathering = false;
    // Which of the reads begun last counts.
    int m_request = 0;
    QCheckBox *m_inside;
    QCheckBox *m_together;
    QComboBox *m_kinds;
    bool m_listTouched = false;
    // One at least; what's in the fields is newer than the one showing.
    QList<BatchRename> m_steps;
    int m_step = 0;
    QWidget *m_stepsRow;
    QListWidget *m_stepsList;
    QPushButton *m_addStep;
    QPushButton *m_removeStep;
    QPushButton *m_stepUp;
    QPushButton *m_stepDown;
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
    QComboBox *m_which;
    QCheckBox *m_anywhere;
    QComboBox *m_remove;
    QSpinBox *m_count;
    PlaceEdit *m_from;
    PlaceEdit *m_to;
    QCheckBox *m_everyRange;
    QComboBox *m_add;
    PlaceEdit *m_at;
    QWidget *m_tableRow;
    QTableWidget *m_table;
    QComboBox *m_extensionChange;
    QCheckBox *m_onlyPart;
    PlaceEdit *m_partFrom;
    PlaceEdit *m_partTo;
    QWidget *m_capitalChecks;
    QCheckBox *m_keepCapitals;
    QCheckBox *m_romanCapitals;
    QLineEdit *m_smallWords;
    QLineEdit *m_ownWords;
    // Whether files that end in one thing open elsewhere ending in another.
    mutable QHash<QString, bool> m_opensElsewhere;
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
