#include "helpsearch.h"

#include "namematch.h"
#include "shortcutsdialog.h"

#include <QAction>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QRegularExpression>
#include <QSet>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString folded(const QString &text) {
    return NameMatch::strip(text, true).text.toCaseFolded();
}

// How well `word` fits `title`: 0 a word of it, 1 the start of a word in
// it, 2 anywhere in it, -1 not at all.
int fit(const QString &title, const QString &word) {
    int best = -1;
    for (qsizetype at = title.indexOf(word); at >= 0; at = title.indexOf(word, at + 1)) {
        const bool starts = at == 0 || !title.at(at - 1).isLetterOrNumber();
        const qsizetype end = at + word.size();
        const bool ends = end >= title.size() || !title.at(end).isLetterOrNumber();
        const int f = starts ? (ends ? 0 : 1) : 2;
        best = best < 0 ? f : std::min(best, f);
    }
    return best;
}

void collect(const QMenu *menu, const QString &where, QList<HelpSearch::Entry> *entries) {
    for (QAction *a : menu->actions()) {
        if (a->isSeparator() || !a->isVisible() || a->text().isEmpty())
            continue;
        const QString name = ShortcutsDialog::plain(a->text());
        if (a->menu()) {
            collect(a->menu(), where + QStringLiteral(" ▸ ") + name, entries);
            continue;
        }
        HelpSearch::Entry e;
        e.kind = HelpSearch::Entry::Kind::Command;
        e.title = name;
        e.where = where;
        e.text = a->toolTip() == name ? a->statusTip() : a->toolTip() + ' ' + a->statusTip();
        e.action = a;
        entries->append(e);
    }
}

// Markdown's marks taken out, for searching.
QString plainText(QString text) {
    static const QRegularExpression link(QStringLiteral("\\]\\([^)]*\\)"));
    text.replace(link, QStringLiteral("]"));
    for (const char *mark : {"**", "`", "[", "]", "_"})
        text.remove(QLatin1String(mark));
    return text.simplified();
}

} // namespace

QList<HelpSearch::Entry> HelpSearch::commands(const QMenuBar *bar) {
    QList<Entry> entries;
    for (QAction *a : bar->actions())
        if (a->menu() && a->isVisible())
            collect(a->menu(), ShortcutsDialog::plain(a->text()), &entries);
    return entries;
}

QList<HelpSearch::Entry> HelpSearch::sections(const QString &markdown) {
    QList<Entry> entries;
    QString part;
    QString text;
    const auto finish = [&] {
        if (!entries.isEmpty())
            entries.last().text = plainText(text);
        text.clear();
    };
    for (const QString &line : markdown.split('\n')) {
        static const QRegularExpression heading(QStringLiteral("^(#{2,4})\\s+(.+)$"));
        const QRegularExpressionMatch m = heading.match(line);
        if (!m.hasMatch()) {
            text += line + '\n';
            continue;
        }
        finish();
        const QString title = m.captured(2).trimmed();
        // The guide's own list of contents isn't a section to show.
        if (title == QLatin1String("Contents"))
            continue;
        Entry e;
        e.title = title;
        if (m.captured(1).size() == 2)
            part = title;
        else
            e.where = part;
        entries << e;
    }
    finish();
    return entries;
}

QList<HelpSearch::Entry> HelpSearch::rank(const QList<Entry> &entries, const QString &typed, int max) {
    // Words that say nothing about what's wanted.
    static const QSet<QString> skipped = {"how", "do", "does", "can", "to", "the", "an", "my", "is", "it", "of",
                                          "in", "on", "at", "for", "with", "what", "where", "when", "why",
                                          "and", "or", "from", "into", "this", "that", "these", "you", "me",
                                          "want", "make", "get", "some"};
    QStringList words;
    for (const QString &word :
         folded(typed).split(QRegularExpression(QStringLiteral("[^\\w\\p{M}']+"), QRegularExpression::UseUnicodePropertiesOption),
                             Qt::SkipEmptyParts))
        // One letter says nothing, but one Chinese character is a word.
        if ((word.size() > 1 || word.at(0).unicode() >= 0x2e80) && !skipped.contains(word))
            words << word;
    if (words.isEmpty()) {
        if (!typed.trimmed().isEmpty())
            return {};
        QList<Entry> all;
        for (const Entry &e : entries)
            if (e.kind == Entry::Kind::Section && all.size() < max)
                all << e;
        return all;
    }
    struct Scored {
        int index;
        int score;
    };
    QList<Scored> scored;
    for (int i = 0; i < entries.size(); ++i) {
        const Entry &e = entries.at(i);
        const QString title = folded(e.title);
        const QString rest = folded(e.where + ' ' + e.text);
        int score = 0;
        bool all = true;
        for (const QString &word : words) {
            const int f = fit(title, word);
            if (f >= 0) {
                score += f;
            } else if (fit(rest, word) >= 0 && fit(rest, word) < 2) {
                score += 6;
            } else {
                all = false;
                break;
            }
        }
        if (all)
            scored << Scored{i, score};
    }
    std::stable_sort(scored.begin(), scored.end(), [&](const Scored &a, const Scored &b) {
        if (a.score != b.score)
            return a.score < b.score;
        return entries.at(a.index).kind == Entry::Kind::Command && entries.at(b.index).kind == Entry::Kind::Section;
    });
    QList<Entry> result;
    for (const Scored &s : std::as_const(scored)) {
        if (result.size() >= max)
            break;
        result << entries.at(s.index);
    }
    return result;
}

HelpSearch::HelpSearch(QWidget *parent)
    : QFrame(parent, Qt::Popup), m_field(new QLineEdit(this)), m_list(new QTreeWidget(this)) {
    setObjectName("helpSearch");
    setFrameShape(QFrame::StyledPanel);
    m_list->setColumnCount(2);
    m_list->setHeaderHidden(true);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    connect(m_list, &QTreeWidget::itemClicked, this, [this] { commit(); });
    m_field->setClearButtonEnabled(true);
    m_field->installEventFilter(this);
    connect(m_field, &QLineEdit::textChanged, this, &HelpSearch::refresh);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);
    layout->addWidget(m_field);
    layout->addWidget(m_list);
}

void HelpSearch::open(const QList<Entry> &entries) {
    m_entries = entries;
    m_field->setPlaceholderText(tr("What do you want to do? Commands to run and parts of the guide"));
    m_field->blockSignals(true);
    m_field->clear();
    m_field->blockSignals(false);
    refresh();

    QWidget *window = parentWidget()->window();
    const int rowHeight = qMax(m_list->sizeHintForRow(0), fontMetrics().height() + 6);
    const int width = qMin(760, window->width() - 40);
    const int height = qMin(16 * rowHeight + m_field->sizeHint().height() + 16, window->height() - 40);
    resize(width, height);
    const QPoint top = window->mapToGlobal(QPoint(window->width() / 2, qMin(80, window->height() / 6)));
    move(top - QPoint(width / 2, 0));
    show();
    m_field->setFocus(Qt::PopupFocusReason);
}

void HelpSearch::refresh() {
    m_shown = rank(m_entries, m_field->text());
    m_list->clear();
    const QColor dim = palette().color(QPalette::PlaceholderText);
    for (const Entry &e : std::as_const(m_shown)) {
        const bool command = e.kind == Entry::Kind::Command;
        QString where = command ? e.where : tr("User Guide");
        if (!command && !e.where.isEmpty())
            where += QStringLiteral(" ▸ ") + e.where;
        auto *item = new QTreeWidgetItem(m_list, {e.title, where});
        item->setIcon(0, QIcon::fromTheme(command ? QStringLiteral("system-run") : QStringLiteral("help-contents")));
        item->setForeground(1, dim);
        if (command && e.action && !e.action->isEnabled()) {
            item->setForeground(0, dim);
            item->setToolTip(0, tr("Not available here and now"));
        } else if (command && e.action && !e.action->shortcut().isEmpty()) {
            item->setToolTip(0, e.action->shortcut().toString(QKeySequence::NativeText));
        }
    }
    if (!m_shown.isEmpty())
        m_list->setCurrentItem(m_list->topLevelItem(0));
}

int HelpSearch::currentRow() const {
    return m_list->indexOfTopLevelItem(m_list->currentItem());
}

void HelpSearch::step(int delta) {
    const int count = m_list->topLevelItemCount();
    if (count > 0)
        m_list->setCurrentItem(m_list->topLevelItem(qBound(0, currentRow() + delta, count - 1)));
}

void HelpSearch::commit() {
    if (!isVisible())
        return;
    const int row = currentRow();
    if (row < 0 || row >= m_shown.size())
        return;
    const Entry e = m_shown.at(row);
    if (e.kind == Entry::Kind::Command) {
        if (!e.action || !e.action->isEnabled())
            return;
        hide();
        emit commandChosen(e.action);
        return;
    }
    hide();
    emit sectionChosen(e.title);
}

bool HelpSearch::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_field && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        const int page = qMax(1, m_list->viewport()->height() / qMax(1, m_list->sizeHintForRow(0)) - 1);
        switch (key->key()) {
        case Qt::Key_Down:
            step(1);
            return true;
        case Qt::Key_Up:
            step(-1);
            return true;
        case Qt::Key_PageDown:
            step(page);
            return true;
        case Qt::Key_PageUp:
            step(-page);
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            commit();
            return true;
        case Qt::Key_Escape:
            hide();
            return true;
        default:
            break;
        }
    }
    return QFrame::eventFilter(watched, event);
}
