#include "guidewindow.h"

#include <QAbstractTextDocumentLayout>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFile>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

const QString kSource = QStringLiteral("qrc:/guide/GUIDE.md");
const QString kOnline = QStringLiteral("https://github.com/gsargent70/cargohatch/blob/%1/docs/GUIDE.md");

std::function<bool(const QUrl &)> &urlOpener() {
    static std::function<bool(const QUrl &)> opener = [](const QUrl &url) { return QDesktopServices::openUrl(url); };
    return opener;
}

// Pictures are scaled down to the width of the page, as they would be on
// GitHub, rather than shown at full size, and again when the window changes
// size.
class GuideBrowser : public QTextBrowser {
public:
    using QTextBrowser::QTextBrowser;

protected:
    QVariant loadResource(int type, const QUrl &name) override {
        QVariant resource = QTextBrowser::loadResource(type, name);
        if (type != QTextDocument::ImageResource)
            return resource;
        QImage image = resource.value<QImage>();
        if (image.isNull())
            image.loadFromData(resource.toByteArray());
        if (image.isNull())
            return resource;
        m_originals.insert(name, image);
        return fitted(image);
    }

    void resizeEvent(QResizeEvent *event) override {
        QTextBrowser::resizeEvent(event);
        if (m_originals.isEmpty() || viewport()->width() == m_fittedTo)
            return;
        for (auto it = m_originals.cbegin(); it != m_originals.cend(); ++it)
            document()->addResource(QTextDocument::ImageResource, it.key(), fitted(it.value()));
        document()->markContentsDirty(0, document()->characterCount());
    }

private:
    QImage fitted(const QImage &image) {
        m_fittedTo = viewport()->width();
        const int width = qMax(240, m_fittedTo - int(2 * document()->documentMargin()) - 4);
        return image.width() > width ? image.scaledToWidth(width, Qt::SmoothTransformation) : image;
    }

    QHash<QUrl, QImage> m_originals;
    int m_fittedTo = 0;
};

} // namespace

GuideWindow::GuideWindow(QWidget *parent)
    : QDialog(parent),
      m_find(new QLineEdit(this)),
      m_noMatch(new QLabel(tr("No match"), this)),
      m_contents(new QTreeWidget(this)),
      m_browser(new GuideBrowser(this)),
      m_inBrowser(new QPushButton(tr("Open in &Browser"), this)),
      m_notOpened(new QLabel(this)) {
    setWindowTitle(tr("CargoHatch User Guide"));
    m_find->setPlaceholderText(tr("Find in the guide"));
    m_find->setClearButtonEnabled(true);
    m_noMatch->setForegroundRole(QPalette::PlaceholderText);
    m_noMatch->hide();

    m_contents->setHeaderHidden(true);
    m_contents->setRootIsDecorated(false);
    m_contents->setIndentation(14);
    m_contents->setMinimumWidth(250);

    m_browser->setOpenLinks(false);
    m_browser->setSource(QUrl(kSource), QTextDocument::MarkdownResource);
    m_browser->document()->setDocumentMargin(16);
    fillContents();

    connect(m_contents, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        if (item)
            showHeading(item->text(0));
    });
    connect(m_browser, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (url.scheme() == "http" || url.scheme() == "https" || url.scheme() == "mailto")
            urlOpener()(url);
        else if (!url.fragment().isEmpty())
            showHeading(url.fragment());
    });
    connect(m_find, &QLineEdit::textChanged, this, [this](const QString &text) {
        // Searching again from the top, so the first place shows.
        m_browser->moveCursor(QTextCursor::Start);
        m_noMatch->setVisible(!text.isEmpty() && !find(text));
    });
    connect(m_find, &QLineEdit::returnPressed, this, [this] { m_noMatch->setVisible(!find(m_find->text())); });
    auto *previous = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Return), m_find, nullptr, nullptr,
                                   Qt::WidgetShortcut);
    connect(previous, &QShortcut::activated, this, [this] { m_noMatch->setVisible(!find(m_find->text(), true)); });

    auto *top = new QHBoxLayout;
    top->addWidget(m_find, 1);
    top->addWidget(m_noMatch);
    auto *split = new QSplitter(this);
    split->addWidget(m_contents);
    split->addWidget(m_browser);
    split->setStretchFactor(1, 1);
    split->setSizes({270, 690});
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_inBrowser->setObjectName(QStringLiteral("openInBrowser"));
    m_inBrowser->setAutoDefault(false);
    m_inBrowser->setToolTip(tr("The same guide on the CargoHatch website, for this version, where you are in it"));
    buttons->addButton(m_inBrowser, QDialogButtonBox::ActionRole);
    connect(m_inBrowser, &QPushButton::clicked, this, &GuideWindow::openInBrowser);
    m_notOpened->setObjectName(QStringLiteral("guideNotOpened"));
    m_notOpened->setWordWrap(true);
    m_notOpened->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    m_notOpened->hide();
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(split, 1);
    layout->addWidget(m_notOpened);
    layout->addWidget(buttons);
    resize(980, 740);
}

QString GuideWindow::markdown() {
    QFile file(QStringLiteral(":/guide/GUIDE.md"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QString GuideWindow::slug(const QString &heading) {
    static const QRegularExpression punctuation(QStringLiteral("[^\\w\\- ]"),
                                                QRegularExpression::UseUnicodePropertiesOption);
    QString s = heading.toLower();
    s.remove(punctuation);
    s.replace(' ', '-');
    return s;
}

void GuideWindow::fillContents() {
    QTreeWidgetItem *section = nullptr;
    for (QTextBlock block = m_browser->document()->begin(); block.isValid(); block = block.next()) {
        const int level = block.blockFormat().headingLevel();
        // The guide's own Contents section would only repeat this list.
        if (level == 2 && block.text() != tr("Contents"))
            section = new QTreeWidgetItem(m_contents, {block.text()});
        else if (level == 3 && section)
            new QTreeWidgetItem(section, {block.text()});
    }
    m_contents->expandAll();
}

QUrl GuideWindow::onlineUrl(const QString &version, const QString &anchor) {
    static const QRegularExpression release(QStringLiteral("^\\d+\\.\\d+\\.\\d+$"));
    QUrl url(kOnline.arg(release.match(version).hasMatch() ? QLatin1Char('v') + version : QStringLiteral("master")));
    if (!anchor.isEmpty())
        url.setFragment(anchor);
    return url;
}

void GuideWindow::setUrlOpener(std::function<bool(const QUrl &)> opener) {
    urlOpener() = std::move(opener);
}

bool GuideWindow::openPage(const QUrl &url) {
    return urlOpener()(url);
}

QString GuideWindow::shownAnchor() const {
    const int top = m_browser->verticalScrollBar()->value();
    QString anchor;
    for (QTextBlock block = m_browser->document()->begin(); block.isValid(); block = block.next()) {
        if (block.blockFormat().headingLevel() == 0)
            continue;
        if (m_browser->document()->documentLayout()->blockBoundingRect(block).top() > top + 1)
            break;
        anchor = slug(block.text());
    }
    return anchor;
}

bool GuideWindow::openInBrowser() {
    const QUrl url = onlineUrl(QCoreApplication::applicationVersion(), shownAnchor());
    const bool opened = urlOpener()(url);
    m_notOpened->setText(tr("No web browser opened. The guide is at %1").arg(url.toString()));
    m_notOpened->setVisible(!opened);
    return opened;
}

QStringList GuideWindow::headings() const {
    QStringList list;
    for (QTreeWidgetItemIterator it(m_contents); *it; ++it)
        list << (*it)->text(0);
    return list;
}

bool GuideWindow::showHeading(const QString &title) {
    for (QTextBlock block = m_browser->document()->begin(); block.isValid(); block = block.next()) {
        if (block.blockFormat().headingLevel() == 0)
            continue;
        if (block.text() != title && slug(block.text()) != title)
            continue;
        m_browser->setTextCursor(QTextCursor(block));
        const QRectF rect = m_browser->document()->documentLayout()->blockBoundingRect(block);
        m_browser->verticalScrollBar()->setValue(int(rect.top()));
        return true;
    }
    return false;
}

bool GuideWindow::find(const QString &text, bool backwards) {
    if (text.isEmpty())
        return false;
    const QTextDocument::FindFlags flags = backwards ? QTextDocument::FindBackward : QTextDocument::FindFlags();
    if (m_browser->find(text, flags))
        return true;
    m_browser->moveCursor(backwards ? QTextCursor::End : QTextCursor::Start);
    return m_browser->find(text, flags);
}
