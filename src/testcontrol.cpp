#include "testcontrol.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QRadioButton>
#include <QContextMenuEvent>
#include <QDateTime>
#include <QGroupBox>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocalServer>
#include <QListView>
#include <QLocalSocket>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProgressBar>
#include <QRegularExpression>
#include <QScreen>
#include <QSlider>
#include <QStatusBar>
#include <QTabBar>
#include <QTest>
#include <QTextEdit>
#include <QTimer>
#include <QTreeView>
#include <QWheelEvent>
#include <QWindow>

#include <functional>
#include <tuple>

namespace {

QStringList s_log;
QtMessageHandler s_previousHandler = nullptr;

void keepMessage(QtMsgType type, const QMessageLogContext &context, const QString &message) {
    static const char *kinds[] = {"debug", "warning", "critical", "fatal", "info"};
    s_log << QStringLiteral("%1 %2: %3")
                 .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")),
                      QLatin1String(kinds[qBound(0, int(type), 4)]), message);
    while (s_log.size() > 300)
        s_log.removeFirst();
    if (s_previousHandler)
        s_previousHandler(type, context, message);
}

QByteArray reply(const QJsonObject &object) {
    QJsonObject out = object;
    if (!out.contains(QStringLiteral("ok")))
        out.insert(QStringLiteral("ok"), true);
    return QJsonDocument(out).toJson(QJsonDocument::Compact);
}

QByteArray failure(const QString &message) {
    return reply({{QStringLiteral("ok"), false}, {QStringLiteral("error"), message}});
}

QString idOf(const QWidget *widget) {
    return QStringLiteral("w%1").arg(quintptr(widget), 0, 16);
}

// Menu and button text as a person reads it: no & markers.
QString plain(QString text) {
    // "Open\tEnter": the key shown after a tab isn't part of the name.
    if (const int tab = text.indexOf('\t'); tab >= 0)
        text.truncate(tab);
    text.remove(QRegularExpression(QStringLiteral("&(?!&)")));
    return text.replace(QStringLiteral("&&"), QStringLiteral("&"));
}

bool sameText(const QString &shown, const QString &wanted) {
    const QString a = plain(shown).trimmed();
    if (a == wanted)
        return true;
    // "Preferences" finds "Preferences…".
    return a.endsWith(QChar(0x2026)) && a.chopped(1) == wanted;
}

QWidget *mainWindow() {
    QWidget *active = QApplication::activeWindow();
    if (qobject_cast<QMainWindow *>(active))
        return active;
    for (QWidget *top : QApplication::topLevelWidgets())
        if (top->isVisible() && qobject_cast<QMainWindow *>(top))
            return top;
    return nullptr;
}

QWidget *defaultWindow() {
    if (QWidget *popup = QApplication::activePopupWidget())
        return popup;
    if (QWidget *modal = QApplication::activeModalWidget())
        return modal;
    if (QWidget *active = QApplication::activeWindow())
        return active;
    return mainWindow();
}

// The visible widgets in a steady order: the active window's first, each
// window's parents before their children.
QList<QWidget *> inOrder() {
    QList<QWidget *> out;
    std::function<void(QWidget *)> walk = [&](QWidget *widget) {
        out << widget;
        for (QObject *child : widget->children())
            if (auto *w = qobject_cast<QWidget *>(child); w && w->isVisible() && !w->isWindow())
                walk(w);
    };
    QWidget *first = defaultWindow();
    if (first)
        walk(first);
    for (QWidget *top : QApplication::topLevelWidgets())
        if (top != first && top->isVisible())
            walk(top);
    return out;
}

// A widget by its id from a listing, or by a name:
//   focus, active, main, popup, modal, title=Words (a window whose title has
//   them), #objectName or .ClassName, either with @N for the Nth visible one
//   counting from 0 (the active window's first, parents before children).
QWidget *find(const QString &selector) {
    if (selector.isEmpty() || selector == QLatin1String("active"))
        return defaultWindow();
    // Keys go to an open menu first, as they do for a person.
    if (selector == QLatin1String("focus")) {
        if (QWidget *popup = QApplication::activePopupWidget())
            return popup->focusWidget() ? popup->focusWidget() : popup;
        return QApplication::focusWidget();
    }
    if (selector == QLatin1String("main"))
        return mainWindow();
    if (selector == QLatin1String("popup"))
        return QApplication::activePopupWidget();
    if (selector == QLatin1String("modal"))
        return QApplication::activeModalWidget();
    if (selector.startsWith('w')) {
        const QWidgetList all = QApplication::allWidgets();
        bool ok = false;
        const quintptr address = selector.mid(1).toULongLong(&ok, 16);
        if (ok)
            for (QWidget *widget : all)
                if (quintptr(widget) == address)
                    return widget;
    }
    if (selector.startsWith(QLatin1String("title="))) {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (top->isVisible() && top->windowTitle().contains(selector.mid(6)))
                return top;
        return nullptr;
    }
    // #name and .Class, each with an optional @N.
    if (selector.startsWith('#') || selector.startsWith('.')) {
        QString key = selector.mid(1);
        int wanted = 0;
        if (const int at = key.indexOf('@'); at > 0) {
            wanted = key.mid(at + 1).toInt();
            key.truncate(at);
        }
        const bool byName = selector.startsWith('#');
        const QByteArray className = key.toLatin1();
        QList<QWidget *> found;
        QHash<QWidget *, int> windowRank;
        for (QWidget *widget : inOrder()) {
            if (!windowRank.contains(widget->window()))
                windowRank.insert(widget->window(), windowRank.size());
            if (byName ? widget->objectName() == key : widget->inherits(className.constData()))
                found << widget;
        }
        // Window by window, then as a person reads: top to bottom, then
        // left to right.
        auto place = [&windowRank](QWidget *w) {
            const QPoint at = w->mapTo(w->window(), QPoint());
            return std::make_tuple(windowRank.value(w->window()), at.y(), at.x());
        };
        std::stable_sort(found.begin(), found.end(), [&](QWidget *a, QWidget *b) { return place(a) < place(b); });
        return wanted < found.size() ? found.at(wanted) : nullptr;
    }
    return nullptr;
}

QJsonArray rectOf(const QRect &rect) {
    return {rect.x(), rect.y(), rect.width(), rect.height()};
}

// Where a widget is, in its window's coordinates.
QRect inWindow(const QWidget *widget) {
    return QRect(widget->mapTo(widget->window(), QPoint(0, 0)), widget->size());
}

QJsonObject describe(QWidget *widget) {
    QJsonObject out{{QStringLiteral("id"), idOf(widget)},
                    {QStringLiteral("class"), QString::fromLatin1(widget->metaObject()->className())},
                    {QStringLiteral("rect"), rectOf(inWindow(widget))}};
    if (!widget->objectName().isEmpty())
        out.insert(QStringLiteral("name"), widget->objectName());
    if (!widget->isEnabled())
        out.insert(QStringLiteral("enabled"), false);
    if (widget->hasFocus())
        out.insert(QStringLiteral("focus"), true);
    if (!widget->toolTip().isEmpty())
        out.insert(QStringLiteral("tip"), widget->toolTip());
    auto text = [&out](const QString &value) {
        if (!value.isEmpty())
            out.insert(QStringLiteral("text"), value);
    };
    if (auto *label = qobject_cast<QLabel *>(widget)) {
        text(label->text());
    } else if (auto *button = qobject_cast<QAbstractButton *>(widget)) {
        text(plain(button->text()));
        if (button->isCheckable())
            out.insert(QStringLiteral("checked"), button->isChecked());
    } else if (auto *edit = qobject_cast<QLineEdit *>(widget)) {
        text(edit->text());
        if (!edit->placeholderText().isEmpty())
            out.insert(QStringLiteral("placeholder"), edit->placeholderText());
        if (edit->hasSelectedText())
            out.insert(QStringLiteral("selected"), edit->selectedText());
    } else if (auto *combo = qobject_cast<QComboBox *>(widget)) {
        text(combo->currentText());
        QJsonArray choices;
        for (int i = 0; i < combo->count(); ++i)
            choices << combo->itemText(i);
        out.insert(QStringLiteral("choices"), choices);
    } else if (auto *spin = qobject_cast<QAbstractSpinBox *>(widget)) {
        text(spin->text());
    } else if (auto *group = qobject_cast<QGroupBox *>(widget)) {
        text(plain(group->title()));
        if (group->isCheckable())
            out.insert(QStringLiteral("checked"), group->isChecked());
    } else if (auto *tabs = qobject_cast<QTabBar *>(widget)) {
        QJsonArray names;
        for (int i = 0; i < tabs->count(); ++i)
            names << plain(tabs->tabText(i));
        out.insert(QStringLiteral("tabs"), names);
        out.insert(QStringLiteral("current"), tabs->currentIndex());
    } else if (auto *bar = qobject_cast<QMenuBar *>(widget)) {
        QJsonArray names;
        for (QAction *action : bar->actions())
            names << plain(action->text());
        out.insert(QStringLiteral("menus"), names);
    } else if (auto *status = qobject_cast<QStatusBar *>(widget)) {
        text(status->currentMessage());
    } else if (auto *progress = qobject_cast<QProgressBar *>(widget)) {
        out.insert(QStringLiteral("value"), progress->value());
        out.insert(QStringLiteral("maximum"), progress->maximum());
    } else if (auto *slider = qobject_cast<QSlider *>(widget)) {
        out.insert(QStringLiteral("value"), slider->value());
    } else if (auto *rich = qobject_cast<QTextEdit *>(widget)) {
        text(rich->toPlainText().left(2000));
    } else if (auto *plainEdit = qobject_cast<QPlainTextEdit *>(widget)) {
        text(plainEdit->toPlainText().left(2000));
    } else if (auto *view = qobject_cast<QAbstractItemView *>(widget)) {
        if (view->model())
            out.insert(QStringLiteral("rows"), view->model()->rowCount(view->rootIndex()));
    }
    return out;
}

// Every visible widget in a window, parents before children, with depth.
void listWidgets(QWidget *widget, int depth, QJsonArray &out) {
    QJsonObject entry = describe(widget);
    entry.insert(QStringLiteral("depth"), depth);
    out << entry;
    for (QObject *child : widget->children()) {
        auto *childWidget = qobject_cast<QWidget *>(child);
        if (childWidget && childWidget->isVisible() && !childWidget->isWindow())
            listWidgets(childWidget, depth + 1, out);
    }
}

QJsonObject describeWindow(QWidget *window) {
    QJsonObject out{{QStringLiteral("id"), idOf(window)},
                    {QStringLiteral("class"), QString::fromLatin1(window->metaObject()->className())},
                    {QStringLiteral("title"), window->windowTitle()},
                    {QStringLiteral("size"), QJsonArray{window->width(), window->height()}}};
    if (window == QApplication::activeWindow())
        out.insert(QStringLiteral("active"), true);
    if (window->isModal())
        out.insert(QStringLiteral("modal"), true);
    if (window == QApplication::activePopupWidget())
        out.insert(QStringLiteral("popup"), true);
    return out;
}

QAbstractItemView *viewOf(QWidget *widget) {
    for (QWidget *w = widget; w; w = w->parentWidget())
        if (auto *view = qobject_cast<QAbstractItemView *>(w))
            return view;
    return nullptr;
}

bool columnHidden(QAbstractItemView *view, int column) {
    if (auto *tree = qobject_cast<QTreeView *>(view))
        return tree->isColumnHidden(column);
    return column > 0 && !qobject_cast<QTreeView *>(view);
}

// The rows of a view under its root, and of expanded branches in a tree,
// as shown: every visible column's text, and where the row is.
void listItems(QAbstractItemView *view, const QModelIndex &parent, int depth, int limit, QJsonArray &out,
               const std::function<bool(const QModelIndex &)> &stop = {}) {
    QAbstractItemModel *model = view->model();
    auto *tree = qobject_cast<QTreeView *>(view);
    const int columns = model->columnCount(parent);
    for (int row = 0; row < model->rowCount(parent) && out.size() < limit; ++row) {
        const QModelIndex index = model->index(row, 0, parent);
        if (tree && tree->isRowHidden(row, parent))
            continue;
        // A list filtered as you type hides the rows that don't match.
        if (auto *list = qobject_cast<QListView *>(view); list && !parent.isValid() && list->isRowHidden(row))
            continue;
        if (stop && stop(index))
            return;
        QJsonArray texts;
        for (int column = 0; column < columns; ++column)
            if (!columnHidden(view, column))
                texts << model->index(row, column, parent).data(Qt::DisplayRole).toString();
        const QRect rect = view->visualRect(index);
        QJsonObject entry{{QStringLiteral("text"), texts}};
        if (depth > 0)
            entry.insert(QStringLiteral("depth"), depth);
        if (view->selectionModel() && view->selectionModel()->isSelected(index))
            entry.insert(QStringLiteral("selected"), true);
        if (view->currentIndex() == index)
            entry.insert(QStringLiteral("current"), true);
        // What resting the pointer on it shows (tooltips can't be shown
        // everywhere a test runs).
        if (const QString tip = index.data(Qt::ToolTipRole).toString(); !tip.isEmpty())
            entry.insert(QStringLiteral("tip"), tip);
        if (const QVariant check = index.data(Qt::CheckStateRole); check.isValid())
            entry.insert(QStringLiteral("checked"), check.toInt() == Qt::Checked);
        // Only the part that shows: a row can run on under a scroll bar.
        const QRect shown = rect & view->viewport()->rect();
        if (rect.isValid() && !shown.isEmpty())
            entry.insert(QStringLiteral("rect"),
                         rectOf(QRect(view->viewport()->mapTo(view->window(), shown.topLeft()), shown.size())));
        out << entry;
        if (tree && tree->isExpanded(index))
            listItems(view, index, depth + 1, limit, out, stop);
    }
}

// The row whose first column says `name`, searched as listItems does.
QModelIndex findItem(QAbstractItemView *view, const QString &name) {
    QModelIndex found;
    QJsonArray ignored;
    listItems(view, view->rootIndex(), 0, 100000, ignored, [&](const QModelIndex &index) {
        if (index.data(Qt::DisplayRole).toString() == name)
            found = index;
        return found.isValid();
    });
    return found;
}

// Opens the menus on the way to an action, so ones that fill or update
// themselves when they open are as a person would see them.
QAction *findAction(const QList<QAction *> &actions, const QStringList &path) {
    for (QAction *action : actions) {
        if (action->isSeparator() || !action->isVisible())
            continue;
        if (!sameText(action->text(), path.first()))
            continue;
        if (path.size() == 1)
            return action;
        if (QMenu *menu = action->menu()) {
            emit menu->aboutToShow();
            if (QAction *inner = findAction(menu->actions(), path.mid(1)))
                return inner;
        }
    }
    return nullptr;
}

void listActions(const QList<QAction *> &actions, const QString &prefix, QJsonArray &out) {
    for (QAction *action : actions) {
        if (action->isSeparator() || !action->isVisible())
            continue;
        const QString path = prefix + plain(action->text());
        if (QMenu *menu = action->menu()) {
            emit menu->aboutToShow();
            listActions(menu->actions(), path + '/', out);
            continue;
        }
        QJsonObject entry{{QStringLiteral("path"), path}};
        if (!action->shortcut().isEmpty())
            entry.insert(QStringLiteral("keys"), action->shortcut().toString(QKeySequence::PortableText));
        if (!action->isEnabled())
            entry.insert(QStringLiteral("enabled"), false);
        if (action->isCheckable())
            entry.insert(QStringLiteral("checked"), action->isChecked());
        out << entry;
    }
}

Qt::KeyboardModifiers modifiersFrom(const QStringList &words) {
    Qt::KeyboardModifiers modifiers;
    for (const QString &word : words) {
        if (word == QLatin1String("ctrl"))
            modifiers |= Qt::ControlModifier;
        else if (word == QLatin1String("shift"))
            modifiers |= Qt::ShiftModifier;
        else if (word == QLatin1String("alt"))
            modifiers |= Qt::AltModifier;
        else if (word == QLatin1String("meta"))
            modifiers |= Qt::MetaModifier;
    }
    return modifiers;
}

Qt::MouseButton buttonFrom(const QStringList &words) {
    if (words.contains(QLatin1String("right")))
        return Qt::RightButton;
    if (words.contains(QLatin1String("middle")))
        return Qt::MiddleButton;
    if (words.contains(QLatin1String("back")))
        return Qt::BackButton;
    if (words.contains(QLatin1String("forward")))
        return Qt::ForwardButton;
    return Qt::LeftButton;
}

// Input goes to a window as if a person had clicked into it first: the
// window is made active (keyboard shortcuts only work in the active
// window), unless a menu is open over it.
void activate(QWidget *widget) {
    if (!widget || QApplication::activePopupWidget())
        return;
    QWidget *window = widget->window();
    if (window != QApplication::activeWindow()) {
        window->activateWindow();
        QCoreApplication::processEvents();
    }
}

// A window waiting for an answer blocks the others, for a person. Input
// made here would get past it, so it's refused instead.
QString blockedBy(const QWidget *target) {
    QWidget *modal = QApplication::activeModalWidget();
    if (!modal || !target || target->window() == modal || modal->isAncestorOf(target))
        return {};
    if (QWidget *popup = QApplication::activePopupWidget(); popup && target->window() == popup)
        return {};
    return modal->windowTitle().isEmpty() ? QStringLiteral("a window") : modal->windowTitle();
}

QByteArray blockedReply(const QWidget *target) {
    return failure(QStringLiteral("“%1” is waiting for an answer first.").arg(blockedBy(target)));
}

void later(std::function<void()> work) {
    QTimer::singleShot(0, qApp, std::move(work));
}

// Clicks as a person would: press, release, and for a double click the
// second press as a double-click event.
void clickAt(QWidget *target, QPoint at, const QStringList &words) {
    const QPointer<QWidget> guard(target);
    const Qt::MouseButton button = buttonFrom(words);
    const Qt::KeyboardModifiers modifiers = modifiersFrom(words);
    const bool twice = words.contains(QLatin1String("double"));
    later([guard, at, button, modifiers, twice] {
        if (!guard)
            return;
        activate(guard.data());
        // mouseDClick is only the second click; a person's double click
        // starts with a whole first one.
        QTest::mouseClick(guard.data(), button, modifiers, at);
        if (twice && guard)
            QTest::mouseDClick(guard.data(), button, modifiers, at);
        // The desktop turns a right click into a request for a menu; input
        // made here doesn't get that, so it's sent as well.
        if (button == Qt::RightButton && guard) {
            QContextMenuEvent event(QContextMenuEvent::Mouse, at, guard->mapToGlobal(at), modifiers);
            QApplication::sendEvent(guard.data(), &event);
        }
    });
}

using Command = std::function<QByteArray(const QStringList &)>;

QHash<QString, Command> &commands() {
    static QHash<QString, Command> table;
    if (!table.isEmpty())
        return table;

    table.insert(QStringLiteral("ping"), [](const QStringList &) { return reply({}); });

    table.insert(QStringLiteral("windows"), [](const QStringList &) {
        QJsonArray windows;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (top->isVisible())
                windows << describeWindow(top);
        QJsonObject out{{QStringLiteral("windows"), windows}};
        if (QWidget *focus = QApplication::focusWidget())
            out.insert(QStringLiteral("focus"), idOf(focus));
        return reply(out);
    });

    table.insert(QStringLiteral("widgets"), [](const QStringList &args) {
        QWidget *widget = find(args.value(0));
        if (!widget)
            return failure(QStringLiteral("No such widget."));
        QJsonArray list;
        listWidgets(widget, 0, list);
        return reply({{QStringLiteral("widgets"), list}});
    });

    table.insert(QStringLiteral("items"), [](const QStringList &args) {
        QAbstractItemView *view = viewOf(find(args.value(0, QStringLiteral("focus"))));
        if (!view || !view->model())
            return failure(QStringLiteral("That isn't a list or a tree."));
        QJsonArray rows;
        listItems(view, view->rootIndex(), 0, args.value(1, QStringLiteral("500")).toInt(), rows);
        QJsonArray columns;
        auto *tree = qobject_cast<QTreeView *>(view);
        for (int column = 0; column < view->model()->columnCount(view->rootIndex()); ++column) {
            if (columnHidden(view, column))
                continue;
            QJsonObject entry{
                {QStringLiteral("title"), view->model()->headerData(column, Qt::Horizontal).toString()}};
            if (tree)
                entry.insert(QStringLiteral("width"), tree->columnWidth(column));
            columns << entry;
        }
        return reply({{QStringLiteral("id"), idOf(view)},
                      {QStringLiteral("class"), QString::fromLatin1(view->metaObject()->className())},
                      {QStringLiteral("columns"), columns},
                      {QStringLiteral("viewport"), rectOf(inWindow(view->viewport()))},
                      {QStringLiteral("items"), rows}});
    });

    table.insert(QStringLiteral("actions"), [](const QStringList &args) {
        QWidget *window = args.isEmpty() ? mainWindow() : find(args.value(0));
        QList<QAction *> actions;
        if (auto *menu = qobject_cast<QMenu *>(window))
            actions = menu->actions();
        else if (auto *main = qobject_cast<QMainWindow *>(window))
            actions = main->menuBar()->actions();
        else
            return failure(QStringLiteral("No menus there."));
        QJsonArray list;
        listActions(actions, QString(), list);
        return reply({{QStringLiteral("actions"), list}});
    });

    // trigger "View/Bigger Text" [window]: the menu bar's command. With a
    // menu open (a right-click menu), its item is clicked instead; an item
    // with a submenu opens it, so the next trigger picks from that.
    table.insert(QStringLiteral("trigger"), [](const QStringList &args) {
        if (args.isEmpty())
            return failure(QStringLiteral("Say which command."));
        const QStringList path = args.first().split('/');
        if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget()); menu && args.size() < 2) {
            // The whole text first: an item can have a path in its name.
            QAction *action = findAction(menu->actions(), {args.first()});
            if (!action)
                action = findAction(menu->actions(), path.mid(0, 1));
            if (!action)
                return failure(QStringLiteral("The open menu has no “%1”.").arg(path.first()));
            if (!action->isEnabled())
                return failure(QStringLiteral("“%1” is greyed out.").arg(path.first()));
            clickAt(menu, menu->actionGeometry(action).center(), {});
            return reply({{QStringLiteral("queued"), true}});
        }
        auto *main = qobject_cast<QMainWindow *>(args.size() > 1 ? find(args.at(1)) : mainWindow());
        if (!main)
            return failure(QStringLiteral("No window with menus."));
        if (!blockedBy(main).isEmpty())
            return blockedReply(main);
        QAction *action = findAction(main->menuBar()->actions(), path);
        if (!action)
            return failure(QStringLiteral("There is no “%1”.").arg(args.first()));
        if (!action->isEnabled())
            return failure(QStringLiteral("“%1” is greyed out.").arg(args.first()));
        const QPointer<QAction> guard(action);
        later([guard] {
            if (guard)
                guard->trigger();
        });
        return reply({{QStringLiteral("queued"), true}});
    });

    // key "Ctrl+=" [widget]: the keys, as typed, to the widget with the
    // focus (or the one named); a comma separates keys pressed in turn.
    table.insert(QStringLiteral("key"), [](const QStringList &args) {
        if (args.isEmpty())
            return failure(QStringLiteral("Say which keys."));
        const QKeySequence keys(args.first(), QKeySequence::PortableText);
        if (keys.isEmpty())
            return failure(QStringLiteral("“%1” isn't a key.").arg(args.first()));
        const QString target = args.value(1, QStringLiteral("focus"));
        if (target != QLatin1String("focus") && !find(target))
            return failure(QStringLiteral("No such widget."));
        if (target != QLatin1String("focus") && !blockedBy(find(target)).isEmpty())
            return blockedReply(find(target));
        later([keys, target] {
            QWidget *widget = find(target);
            if (!widget)
                widget = defaultWindow();
            activate(widget);
            if (target == QLatin1String("focus") && QApplication::focusWidget() && !QApplication::activePopupWidget())
                widget = QApplication::focusWidget();
            if (widget)
                QTest::keySequence(widget, keys);
        });
        return reply({{QStringLiteral("queued"), true}});
    });

    table.insert(QStringLiteral("type"), [](const QStringList &args) {
        const QString text = args.value(0);
        const QString target = args.value(1, QStringLiteral("focus"));
        if (target != QLatin1String("focus") && !find(target))
            return failure(QStringLiteral("No such widget."));
        if (target != QLatin1String("focus") && !blockedBy(find(target)).isEmpty())
            return blockedReply(find(target));
        later([text, target] {
            QWidget *widget = find(target);
            if (!widget)
                widget = defaultWindow();
            activate(widget);
            if (target == QLatin1String("focus") && QApplication::focusWidget() && !QApplication::activePopupWidget())
                widget = QApplication::focusWidget();
            if (widget)
                QTest::keyClicks(widget, text);
        });
        return reply({{QStringLiteral("queued"), true}});
    });

    // settext <widget> <text>: focus a field, select what's there and type
    // over it.
    table.insert(QStringLiteral("settext"), [](const QStringList &args) {
        QWidget *widget = find(args.value(0));
        if (!widget)
            return failure(QStringLiteral("No such widget."));
        if (!blockedBy(widget).isEmpty())
            return blockedReply(widget);
        const QPointer<QWidget> guard(widget);
        const QString text = args.value(1);
        later([guard, text] {
            if (!guard)
                return;
            activate(guard.data());
            guard->setFocus(Qt::OtherFocusReason);
            if (auto *edit = qobject_cast<QLineEdit *>(guard.data()))
                edit->selectAll();
            else if (auto *spin = qobject_cast<QAbstractSpinBox *>(guard.data()))
                spin->selectAll();
            else if (auto *combo = qobject_cast<QComboBox *>(guard.data()); combo && combo->lineEdit())
                combo->lineEdit()->selectAll();
            else
                QTest::keySequence(guard.data(), QKeySequence::SelectAll);
            if (text.isEmpty())
                QTest::keyClick(guard.data(), Qt::Key_Delete);
            else
                QTest::keyClicks(guard.data(), text);
        });
        return reply({{QStringLiteral("queued"), true}});
    });

    // choose <combo> <text>: picks a choice as a person does from the list.
    table.insert(QStringLiteral("choose"), [](const QStringList &args) {
        auto *combo = qobject_cast<QComboBox *>(find(args.value(0)));
        if (!combo)
            return failure(QStringLiteral("That isn't a list of choices."));
        if (!blockedBy(combo).isEmpty())
            return blockedReply(combo);
        int index = -1;
        for (int i = 0; i < combo->count() && index < 0; ++i)
            if (sameText(combo->itemText(i), args.value(1)))
                index = i;
        if (index < 0)
            return failure(QStringLiteral("There's no choice “%1”.").arg(args.value(1)));
        const QPointer<QComboBox> guard(combo);
        later([guard, index] {
            if (!guard)
                return;
            guard->setCurrentIndex(index);
            emit guard->activated(index);
            emit guard->textActivated(guard->itemText(index));
        });
        return reply({{QStringLiteral("queued"), true}});
    });

    // click <widget> [x y] [right|middle|back|forward] [double] [ctrl shift alt]:
    // at x, y in the widget (its middle if not given).
    table.insert(QStringLiteral("click"), [](const QStringList &args) {
        QWidget *widget = find(args.value(0));
        if (!widget)
            return failure(QStringLiteral("No such widget."));
        QStringList words = args.mid(1);
        QPoint at = widget->rect().center();
        bool xOk = false, yOk = false;
        const int x = words.value(0).toInt(&xOk), y = words.value(1).toInt(&yOk);
        if (xOk && yOk) {
            at = QPoint(x, y);
            words = words.mid(2);
            // A point in a window goes to the widget under it.
            if (widget->isWindow())
                if (QWidget *child = widget->childAt(at)) {
                    at = child->mapFrom(widget, at);
                    widget = child;
                }
        } else if (auto *view = qobject_cast<QAbstractItemView *>(widget)) {
            widget = view->viewport();
            at = widget->rect().center();
        } else if (qobject_cast<QCheckBox *>(widget) || qobject_cast<QRadioButton *>(widget)) {
            // On its box, as a person clicks it: the middle of a wide one
            // is past its label, where a click doesn't count.
            at = QPoint(qMin(8, widget->width() / 2), widget->height() / 2);
        }
        if (!blockedBy(widget).isEmpty())
            return blockedReply(widget);
        clickAt(widget, at, words);
        return reply({{QStringLiteral("queued"), true}, {QStringLiteral("target"), idOf(widget)}});
    });

    // clickitem <view> <name> [right] [double] [ctrl shift]: the row whose
    // first column says name, scrolled to first.
    table.insert(QStringLiteral("clickitem"), [](const QStringList &args) {
        QAbstractItemView *view = viewOf(find(args.value(0)));
        if (!view || !view->model())
            return failure(QStringLiteral("That isn't a list or a tree."));
        const QModelIndex index = findItem(view, args.value(1));
        if (!index.isValid())
            return failure(QStringLiteral("There's no “%1” in that list.").arg(args.value(1)));
        if (!blockedBy(view).isEmpty())
            return blockedReply(view);
        view->scrollTo(index);
        QRect rect = view->visualRect(index) & view->viewport()->rect();
        // Not the middle of a wide first column: the name is at its left.
        const QPoint at(rect.left() + qMin(rect.width() / 2, 40), rect.center().y());
        clickAt(view->viewport(), at, args.mid(2));
        return reply({{QStringLiteral("queued"), true}});
    });

    // wheel <widget> <notches> [ctrl shift alt]: up is positive.
    table.insert(QStringLiteral("wheel"), [](const QStringList &args) {
        QWidget *widget = find(args.value(0));
        if (!widget)
            return failure(QStringLiteral("No such widget."));
        if (!blockedBy(widget).isEmpty())
            return blockedReply(widget);
        if (auto *view = qobject_cast<QAbstractItemView *>(widget))
            widget = view->viewport();
        const int notches = args.value(1, QStringLiteral("1")).toInt();
        const Qt::KeyboardModifiers modifiers = modifiersFrom(args.mid(2));
        const QPointer<QWidget> guard(widget);
        later([guard, notches, modifiers] {
            if (!guard)
                return;
            activate(guard.data());
            const QPointF at = guard->rect().center();
            QWheelEvent event(at, guard->mapToGlobal(at), QPoint(), QPoint(0, 120 * notches), Qt::NoButton,
                              modifiers, Qt::NoScrollPhase, false);
            QApplication::sendEvent(guard.data(), &event);
        });
        return reply({{QStringLiteral("queued"), true}});
    });

    // grab <file.png> [widget]: what the window (or widget) shows, drawn by
    // the program itself, so nothing else on the desktop is in it.
    table.insert(QStringLiteral("grab"), [](const QStringList &args) {
        QWidget *widget = find(args.value(1));
        if (!widget)
            return failure(QStringLiteral("No such widget."));
        const QPixmap picture = widget->grab();
        if (!picture.save(args.value(0)))
            return failure(QStringLiteral("Couldn't save %1.").arg(args.value(0)));
        return reply({{QStringLiteral("file"), args.value(0)},
                      {QStringLiteral("size"), QJsonArray{picture.width(), picture.height()}}});
    });

    table.insert(QStringLiteral("activate"), [](const QStringList &args) {
        QWidget *widget = find(args.value(0));
        if (!widget)
            return failure(QStringLiteral("No such widget."));
        activate(widget);
        return reply({});
    });

    table.insert(QStringLiteral("resize"), [](const QStringList &args) {
        QWidget *widget = find(args.value(0));
        if (!widget)
            return failure(QStringLiteral("No such widget."));
        widget->window()->resize(args.value(1).toInt(), args.value(2).toInt());
        return reply({});
    });

    table.insert(QStringLiteral("close"), [](const QStringList &args) {
        const QPointer<QWidget> guard(find(args.value(0)));
        if (!guard)
            return failure(QStringLiteral("No such widget."));
        later([guard] {
            if (guard)
                guard->window()->close();
        });
        return reply({{QStringLiteral("queued"), true}});
    });

    // log [n]: Qt's warnings and other messages since the start.
    table.insert(QStringLiteral("log"), [](const QStringList &args) {
        const int count = args.value(0, QStringLiteral("50")).toInt();
        return reply({{QStringLiteral("log"), QJsonArray::fromStringList(s_log.mid(qMax(0, s_log.size() - count)))}});
    });

    table.insert(QStringLiteral("quit"), [](const QStringList &) {
        later([] { QApplication::quit(); });
        return reply({{QStringLiteral("queued"), true}});
    });
    return table;
}

QLocalServer *s_server = nullptr;

QByteArray runWords(const QStringList &words) {
    if (words.isEmpty())
        return failure(QStringLiteral("No command."));
    const auto command = commands().constFind(words.first());
    if (command == commands().constEnd())
        return failure(QStringLiteral("There's no command “%1”.").arg(words.first()));
    return (*command)(words.mid(1));
}

void waitFor(QLocalSocket *socket, int remaining, const QStringList &command) {
    const QByteArray answer = runWords(command);
    if (answer.contains("\"ok\":true") || remaining <= 0) {
        socket->write(answer + '\n');
        socket->flush();
        return;
    }
    const QPointer<QLocalSocket> guard(socket);
    QTimer::singleShot(50, socket, [guard, remaining, command] {
        if (guard)
            waitFor(guard.data(), remaining - 50, command);
    });
}

void serve(QLocalSocket *socket) {
    QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    QObject::connect(socket, &QLocalSocket::readyRead, socket, [socket] {
        while (socket->canReadLine()) {
            const QString line = QString::fromUtf8(socket->readLine()).trimmed();
            const QStringList words = QProcess::splitCommand(line);
            // wait <ms> <command…>: runs the command every 50 ms until it
            // succeeds or the time is up, and answers with its last reply;
            // e.g. `wait 2000 widgets popup` waits for a menu to open.
            if (words.value(0) == QLatin1String("wait") && words.size() > 2) {
                waitFor(socket, words.at(1).toInt(), words.mid(2));
                continue;
            }
            // settle [ms]: answers after that long, so queued input and the
            // windows it opens have happened.
            if (words.value(0) == QLatin1String("settle")) {
                const QPointer<QLocalSocket> guard(socket);
                QTimer::singleShot(words.value(1, QStringLiteral("200")).toInt(), socket, [guard] {
                    if (guard) {
                        guard->write(reply({}) + '\n');
                        guard->flush();
                    }
                });
                continue;
            }
            socket->write(TestControl::run(line) + '\n');
            socket->flush();
        }
    });
}

} // namespace

bool TestControl::start(const QString &path) {
    if (s_server)
        return true;
    // Another copy still answering there keeps it; only a socket left by
    // one that's gone is cleared away.
    {
        QLocalSocket probe;
        probe.connectToServer(path);
        if (probe.waitForConnected(500)) {
            qWarning().noquote() << "Test control: another copy is already listening on" << path;
            return false;
        }
    }
    s_previousHandler = qInstallMessageHandler(keepMessage);
    QLocalServer::removeServer(path);
    s_server = new QLocalServer(qApp);
    s_server->setSocketOptions(QLocalServer::UserAccessOption);
    QObject::connect(s_server, &QLocalServer::newConnection, s_server, [] {
        while (QLocalSocket *socket = s_server->nextPendingConnection())
            serve(socket);
    });
    if (!s_server->listen(path)) {
        qWarning().noquote() << "Test control can't listen on" << path << ':' << s_server->errorString();
        return false;
    }
    return true;
}

QByteArray TestControl::run(const QString &line) {
    return runWords(QProcess::splitCommand(line));
}
