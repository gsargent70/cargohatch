#include "quickgo.h"

#include "folderaliases.h"
#include "namematch.h"

#include <QApplication>
#include <QDir>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QHash>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QRegularExpression>
#include <QSet>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString folded(const QString &text) {
    return NameMatch::strip(text, true).text.toCaseFolded();
}

QString lastPart(const QString &path) {
    const QString name = QFileInfo(path).fileName();
    return name.isEmpty() ? path : name;
}

// How well `word` fits `name`: 0 is the name itself, 1 the start of it, 2
// the start of a word in it, 3 anywhere in it, -1 not at all.
int fit(const QString &name, const QString &word) {
    if (name == word)
        return 0;
    if (name.startsWith(word))
        return 1;
    for (qsizetype at = name.indexOf(word); at >= 0; at = name.indexOf(word, at + 1))
        if (!name.at(at - 1).isLetterOrNumber())
            return 2;
    return name.contains(word) ? 3 : -1;
}

QString shortened(const QString &path) {
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    if (path.startsWith(home + '/'))
        return '~' + path.mid(home.size());
    return path;
}

} // namespace

QList<QuickGo::Place> QuickGo::rank(const QList<Place> &places, const QString &typed, int max) {
    // Each folder once, from the first kind that offers it.
    QList<Place> unique;
    QHash<QString, qsizetype> seen;
    for (const Place &p : places) {
        const QString key = QDir::cleanPath(p.path);
        if (auto it = seen.constFind(key); it != seen.cend()) {
            if (int(p.kind) < int(unique.at(*it).kind))
                unique[*it] = p;
            continue;
        }
        seen.insert(key, unique.size());
        unique << p;
    }
    const QStringList words = folded(typed).split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        std::stable_sort(unique.begin(), unique.end(),
                         [](const Place &a, const Place &b) { return a.kind == Kind::Typed && b.kind != Kind::Typed; });
        return unique.mid(0, max);
    }

    struct Scored {
        Place place;
        int score;
    };
    QList<Scored> scored;
    for (const Place &p : std::as_const(unique)) {
        const QString name = folded(lastPart(p.path));
        const QString label = folded(p.label);
        const QString path = folded(p.path);
        int score = 0;
        bool all = true;
        for (const QString &word : words) {
            int best = 4;
            for (const QString &in : {name, label}) {
                const int f = fit(in, word);
                if (f >= 0)
                    best = std::min(best, f);
            }
            if (best == 4 && !path.contains(word)) {
                all = false;
                break;
            }
            score += best;
        }
        if (!all)
            continue;
        // Typed paths first, whatever the score.
        if (p.kind == Kind::Typed)
            score = -1;
        scored << Scored{p, score};
    }
    std::stable_sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b) {
        if (a.score != b.score)
            return a.score < b.score;
        if (a.place.kind != b.place.kind)
            return int(a.place.kind) < int(b.place.kind);
        return a.place.path.size() < b.place.path.size();
    });
    QList<Place> result;
    for (const Scored &s : std::as_const(scored)) {
        if (result.size() >= max)
            break;
        result << s.place;
    }
    return result;
}

QString QuickGo::kindName(Kind kind) {
    switch (kind) {
    case Kind::Typed:
        return tr("Typed");
    case Kind::Tab:
        return tr("Open tab");
    case Kind::Alias:
        return tr("Alias");
    case Kind::Favorite:
        return tr("Favourite");
    case Kind::Frequent:
        return tr("Frequent");
    case Kind::Recent:
        return tr("Recent");
    }
    return {};
}

QuickGo::QuickGo(QWidget *parent)
    : QFrame(parent, Qt::Popup), m_field(new QLineEdit(this)), m_list(new QTreeWidget(this)) {
    setFrameShape(QFrame::StyledPanel);
    m_list->setColumnCount(3);
    m_list->setHeaderHidden(true);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    connect(m_list, &QTreeWidget::itemClicked, this, [this] {
        commit(QApplication::keyboardModifiers() & Qt::ControlModifier ? Where::NewTab : Where::Here);
    });
    m_field->setClearButtonEnabled(true);
    m_field->installEventFilter(this);
    connect(m_field, &QLineEdit::textChanged, this, &QuickGo::refresh);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);
    layout->addWidget(m_field);
    layout->addWidget(m_list);
}

void QuickGo::open(const QList<Place> &places) {
    m_places = places;
    m_field->setPlaceholderText(tr("Type part of a folder's name, an alias or a path"));
    m_field->blockSignals(true);
    m_field->clear();
    m_field->blockSignals(false);
    refresh();

    QWidget *window = parentWidget()->window();
    const int rowHeight = qMax(m_list->sizeHintForRow(0), fontMetrics().height() + 6);
    const int width = qMin(720, window->width() - 40);
    const int height = qMin(14 * rowHeight + m_field->sizeHint().height() + 16, window->height() - 40);
    resize(width, height);
    const QPoint top = window->mapToGlobal(QPoint(window->width() / 2, qMin(80, window->height() / 6)));
    move(top - QPoint(width / 2, 0));
    show();
    m_field->setFocus(Qt::PopupFocusReason);
}

void QuickGo::refresh() {
    const QString text = m_field->text().trimmed();
    QList<Place> places = m_places;
    // A path or alias typed in full is offered first, if it's a folder.
    if (text.startsWith('/') || text.startsWith('~')) {
        const QString path = FolderAliases::expand(text);
        if (!path.isEmpty() && QFileInfo(path).isDir())
            places.prepend(Place{QDir::cleanPath(path), text, Kind::Typed});
    }
    m_shown = rank(places, text);

    m_list->clear();
    const QIcon folder = QFileIconProvider().icon(QFileIconProvider::Folder);
    const QColor dim = palette().color(QPalette::PlaceholderText);
    for (const Place &p : std::as_const(m_shown)) {
        auto *item = new QTreeWidgetItem(m_list, {p.label, shortened(p.path), kindName(p.kind)});
        item->setIcon(0, folder);
        item->setForeground(1, dim);
        item->setForeground(2, dim);
        item->setToolTip(1, p.path);
    }
    if (!m_shown.isEmpty())
        m_list->setCurrentItem(m_list->topLevelItem(0));
}

int QuickGo::currentRow() const {
    return m_list->indexOfTopLevelItem(m_list->currentItem());
}

void QuickGo::step(int delta) {
    const int count = m_list->topLevelItemCount();
    if (count > 0)
        m_list->setCurrentItem(m_list->topLevelItem(qBound(0, currentRow() + delta, count - 1)));
}

void QuickGo::commit(Where where) {
    if (!isVisible())
        return;
    const int row = currentRow();
    hide();
    if (row >= 0 && row < m_shown.size())
        emit chosen(m_shown.at(row).path, where);
}

bool QuickGo::eventFilter(QObject *watched, QEvent *event) {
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
            commit(key->modifiers() & Qt::ControlModifier ? Where::NewTab
                   : key->modifiers() & Qt::ShiftModifier ? Where::OtherSide
                                                          : Where::Here);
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
