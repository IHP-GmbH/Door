#include "roomapihelppanel.h"

#include "mainwindow.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPalette>
#include <QSplitter>
#include <QTextBrowser>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
constexpr char kHelpGrey[] = "#e8eaed";
}

RoomApiHelpPanel::RoomApiHelpPanel(MainWindow *parent)
    : QWidget(parent)
    , m_mainWindow(parent)
{
    setObjectName(QStringLiteral("RoomApiHelpPanel"));
    setMinimumWidth(420);
    setStyleSheet(QStringLiteral(
        "QWidget#RoomApiHelpPanel { background-color: %1; }"
        "QLabel { background: transparent; }"
        "QToolButton { background: transparent; }").arg(QLatin1String(kHelpGrey)));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(4);

    auto *toolbar = new QHBoxLayout;
    toolbar->setSpacing(4);

    m_btnBack = new QToolButton(this);
    m_btnBack->setText(QStringLiteral("←"));
    m_btnBack->setToolTip(tr("Back"));
    m_btnBack->setAutoRaise(true);
    connect(m_btnBack, &QToolButton::clicked, this, &RoomApiHelpPanel::onBack);

    m_btnForward = new QToolButton(this);
    m_btnForward->setText(QStringLiteral("→"));
    m_btnForward->setToolTip(tr("Forward"));
    m_btnForward->setAutoRaise(true);
    connect(m_btnForward, &QToolButton::clicked, this, &RoomApiHelpPanel::onForward);

    auto *btnHome = new QToolButton(this);
    btnHome->setText(tr("Home"));
    btnHome->setToolTip(tr("Python API overview"));
    btnHome->setAutoRaise(true);
    connect(btnHome, &QToolButton::clicked, this, &RoomApiHelpPanel::onHome);

    auto *btnClasses = new QToolButton(this);
    btnClasses->setText(tr("Classes"));
    btnClasses->setToolTip(tr("Python class index"));
    btnClasses->setAutoRaise(true);
    connect(btnClasses, &QToolButton::clicked, this, &RoomApiHelpPanel::onClasses);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Search ROOM Python API…"));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textEdited, this, &RoomApiHelpPanel::onSearchEdited);
    connect(m_search, &QLineEdit::returnPressed, this, &RoomApiHelpPanel::onSearchReturn);

    auto *btnClose = new QToolButton(this);
    btnClose->setText(tr("Close"));
    btnClose->setAutoRaise(true);
    connect(btnClose, &QToolButton::clicked, this, &RoomApiHelpPanel::onClose);

    toolbar->addWidget(m_btnBack);
    toolbar->addWidget(m_btnForward);
    toolbar->addWidget(btnHome);
    toolbar->addWidget(btnClasses);
    toolbar->addWidget(m_search, 1);
    toolbar->addWidget(btnClose);
    root->addLayout(toolbar);

    auto *title = new QLabel(tr("ROOM API Help"), this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    root->addWidget(title);

    auto *split = new QSplitter(Qt::Vertical, this);
    m_hitsHost = new QWidget(split);
    auto *hitsLayout = new QVBoxLayout(m_hitsHost);
    hitsLayout->setContentsMargins(0, 0, 0, 0);
    m_hits = new QListWidget(m_hitsHost);
    m_hits->setAlternatingRowColors(true);
    hitsLayout->addWidget(m_hits);
    m_hitsHost->setVisible(false);
    connect(m_hits, &QListWidget::itemActivated, this, &RoomApiHelpPanel::onHitActivated);
    connect(m_hits, &QListWidget::itemClicked, this, &RoomApiHelpPanel::onHitActivated);

    m_browser = new QTextBrowser(split);
    m_browser->setOpenLinks(false);
    m_browser->setOpenExternalLinks(false);
    m_browser->setStyleSheet(
        QStringLiteral("QTextBrowser { background-color: %1; border: 1px solid #cfd8dc; }")
            .arg(QLatin1String(kHelpGrey)));
    m_browser->document()->setDefaultStyleSheet(
        QStringLiteral("body { background-color: %1; color: #243038; }"
                       "a { color: #0550ae; }"
                       "code, pre { background-color: #dde1e5; }")
            .arg(QLatin1String(kHelpGrey)));
    m_hits->setStyleSheet(
        QStringLiteral("QListWidget { background-color: %1; border: 1px solid #cfd8dc; }")
            .arg(QLatin1String(kHelpGrey)));
    m_search->setStyleSheet(QStringLiteral(
        "QLineEdit { background: #f5f6f7; border: 1px solid #c0c6cb; border-radius: 4px; padding: 3px 6px; }"));
    connect(m_browser, &QTextBrowser::anchorClicked, this, &RoomApiHelpPanel::onAnchorClicked);
    connect(m_browser, &QTextBrowser::backwardAvailable, m_btnBack, &QToolButton::setEnabled);
    connect(m_browser, &QTextBrowser::forwardAvailable, m_btnForward, &QToolButton::setEnabled);

    split->addWidget(m_hitsHost);
    split->addWidget(m_browser);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({120, 400});
    root->addWidget(split, 1);

    updateNavButtons();
}

RoomApiDocIndex *RoomApiHelpPanel::docIndex()
{
    return &m_index;
}

const RoomApiDocIndex *RoomApiHelpPanel::docIndex() const
{
    return &m_index;
}

void RoomApiHelpPanel::ensureLoaded()
{
    if (m_index.isLoaded()) {
        return;
    }
    const QString root = RoomApiDocIndex::resolveDocsRoot();
    if (!m_index.load(root)) {
        m_browser->setHtml(
            tr("<h2>ROOM API docs not found</h2>"
               "<p>Set <b>Settings → Tools → Room → Path</b> to your Room checkout, "
               "or install a Door build that bundles <code>docs/room-html</code>.</p>"
               "<p>Online: "
               "<a href=\"https://ihp-gmbh.github.io/Room/python.html\">"
               "ihp-gmbh.github.io/Room</a></p>"));
        return;
    }
}

void RoomApiHelpPanel::showHome()
{
    ensureLoaded();
    if (m_index.isLoaded()) {
        navigateToUrl(m_index.homeUrl());
    }
}

void RoomApiHelpPanel::showClasses()
{
    ensureLoaded();
    if (m_index.isLoaded()) {
        navigateToUrl(m_index.classesUrl());
    }
}

void RoomApiHelpPanel::navigateToSymbol(const QString &symbol)
{
    searchAndShow(symbol);
}

void RoomApiHelpPanel::searchAndShow(const QString &query)
{
    ensureLoaded();
    const QString q = query.trimmed();
    if (m_search) {
        m_search->setText(q);
    }
    if (!m_index.isLoaded()) {
        return;
    }
    if (q.isEmpty()) {
        if (m_hitsHost) {
            m_hitsHost->setVisible(false);
        }
        showHome();
        return;
    }

    // Populate hit list like the search box.
    onSearchEdited(q);

    if (const RoomApiDocIndex::Entry *e = m_index.lookup(q)) {
        navigateToUrl(m_index.urlFor(*e));
        return;
    }
    const QVector<RoomApiDocIndex::Entry> hits = m_index.search(q, 1);
    if (!hits.isEmpty()) {
        navigateToUrl(m_index.urlFor(hits.first()));
        return;
    }
    // Stay on current/home but keep search results visible.
    if (!m_currentUrl.isValid()) {
        showHome();
    }
}

void RoomApiHelpPanel::pushHistory(const QUrl &url)
{
    if (m_navigatingHistory || !url.isValid()) {
        return;
    }
    if (m_historyIndex >= 0 && m_historyIndex < m_history.size()
        && m_history.at(m_historyIndex) == url) {
        return;
    }
    while (m_history.size() > m_historyIndex + 1) {
        m_history.removeLast();
    }
    m_history.append(url);
    m_historyIndex = m_history.size() - 1;
}

void RoomApiHelpPanel::navigateToUrl(const QUrl &url)
{
    if (!url.isValid()) {
        return;
    }
    if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")) {
        QDesktopServices::openUrl(url);
        return;
    }
    if (!urlAllowed(url) && url.scheme() != QLatin1String("data")) {
        return;
    }

    // Load file HTML and inject a grey page background (Room style.css defaults to white).
    QUrl fileUrl = url;
    const QString fragment = fileUrl.fragment();
    fileUrl.setFragment(QString());
    QString path = fileUrl.toLocalFile();
    if (path.isEmpty() && fileUrl.isRelative() && !m_index.docsRoot().isEmpty()) {
        path = QDir(m_index.docsRoot()).filePath(fileUrl.path().isEmpty() ? fileUrl.toString()
                                                                         : fileUrl.path());
        fileUrl = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());
    }
    if (!path.isEmpty()) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QByteArray raw = f.readAll();
            f.close();
            QString html = QString::fromUtf8(raw);
            const QString inject = QStringLiteral(
                "<style type=\"text/css\">"
                "html, body, .layout, .content, .content-with-toc, .sidebar, .site-header {"
                "  background-color: %1 !important;"
                "}"
                "</style>")
                                     .arg(QLatin1String(kHelpGrey));
            const int headEnd = html.indexOf(QStringLiteral("</head>"), 0, Qt::CaseInsensitive);
            if (headEnd >= 0) {
                html.insert(headEnd, inject);
            } else {
                html.prepend(inject);
            }
            const QString absPath = QFileInfo(path).absoluteFilePath();
            const QUrl absUrl = QUrl::fromLocalFile(absPath);
            m_browser->setSearchPaths(QStringList() << QFileInfo(absPath).absolutePath());
            m_browser->document()->setBaseUrl(absUrl);
            m_browser->setHtml(html);
            m_currentUrl = absUrl;
            if (!fragment.isEmpty()) {
                m_currentUrl.setFragment(fragment);
                m_browser->scrollToAnchor(fragment);
            }
            pushHistory(m_currentUrl);
            updateNavButtons();
            return;
        }
    }

    m_browser->setSource(url);
    m_currentUrl = url;
    pushHistory(url);
    updateNavButtons();
}

void RoomApiHelpPanel::onHome()
{
    showHome();
}

void RoomApiHelpPanel::onBack()
{
    if (m_historyIndex <= 0) {
        return;
    }
    m_navigatingHistory = true;
    --m_historyIndex;
    navigateToUrl(m_history.at(m_historyIndex));
    m_navigatingHistory = false;
    updateNavButtons();
}

void RoomApiHelpPanel::onForward()
{
    if (m_historyIndex < 0 || m_historyIndex + 1 >= m_history.size()) {
        return;
    }
    m_navigatingHistory = true;
    ++m_historyIndex;
    navigateToUrl(m_history.at(m_historyIndex));
    m_navigatingHistory = false;
    updateNavButtons();
}

void RoomApiHelpPanel::onClasses()
{
    showClasses();
}

void RoomApiHelpPanel::onSearchEdited(const QString &text)
{
    ensureLoaded();
    m_hits->clear();
    if (text.trimmed().isEmpty() || !m_index.isLoaded()) {
        m_hitsHost->setVisible(false);
        return;
    }
    const QVector<RoomApiDocIndex::Entry> hits = m_index.search(text, 60);
    for (const RoomApiDocIndex::Entry &e : hits) {
        auto *item = new QListWidgetItem(
            e.display + (e.snippet.isEmpty() ? QString() : QStringLiteral(" — ") + e.snippet));
        item->setData(Qt::UserRole, m_index.urlFor(e));
        item->setToolTip(e.file + (e.fragment.isEmpty() ? QString()
                                                       : QStringLiteral("#") + e.fragment));
        m_hits->addItem(item);
    }
    m_hitsHost->setVisible(!hits.isEmpty());
}

void RoomApiHelpPanel::onSearchReturn()
{
    ensureLoaded();
    const QString q = m_search->text().trimmed();
    if (q.isEmpty()) {
        return;
    }
    // Prefer first search hit; else find-in-page
    if (m_hits->count() > 0) {
        m_hits->setCurrentRow(0);
        onHitActivated();
        return;
    }
    if (m_index.isLoaded()) {
        if (const RoomApiDocIndex::Entry *e = m_index.lookup(q)) {
            navigateToUrl(m_index.urlFor(*e));
            return;
        }
    }
    m_browser->find(q);
}

void RoomApiHelpPanel::onHitActivated()
{
    QListWidgetItem *item = m_hits->currentItem();
    if (!item) {
        return;
    }
    const QUrl url = item->data(Qt::UserRole).toUrl();
    navigateToUrl(url);
}

void RoomApiHelpPanel::onAnchorClicked(const QUrl &url)
{
    // Fragment-only (#cellcontent) — same page.
    if ((url.scheme().isEmpty() || url.isRelative())
        && url.path().isEmpty() && url.fileName().isEmpty() && url.hasFragment()) {
        m_browser->scrollToAnchor(url.fragment());
        QUrl hist = m_currentUrl;
        hist.setFragment(url.fragment());
        pushHistory(hist);
        m_currentUrl = hist;
        updateNavButtons();
        return;
    }

    QUrl base = m_browser->document()->baseUrl();
    if (!base.isValid() || base.isEmpty()) {
        base = m_currentUrl;
    }
    if ((!base.isValid() || base.isEmpty()) && !m_index.docsRoot().isEmpty()) {
        base = QUrl::fromLocalFile(QDir(m_index.docsRoot()).absolutePath() + QLatin1Char('/'));
    }

    QUrl resolved = url;
    if (url.isRelative() || url.scheme().isEmpty()) {
        resolved = base.resolved(url);
    }
    // Normalize to local file URL when possible.
    if (!resolved.isLocalFile() && resolved.scheme() == QLatin1String("file")) {
        resolved = QUrl::fromLocalFile(resolved.toLocalFile());
    }

    if (resolved.scheme() == QLatin1String("http") || resolved.scheme() == QLatin1String("https")) {
        QDesktopServices::openUrl(resolved);
        return;
    }
    if (urlAllowed(resolved)) {
        navigateToUrl(resolved);
        return;
    }
    // Last resort: treat as path under docs root.
    if (!m_index.docsRoot().isEmpty()) {
        const QString name = url.fileName().isEmpty() ? url.path() : url.fileName();
        if (!name.isEmpty()) {
            const QString guess = QDir(m_index.docsRoot()).filePath(QFileInfo(name).fileName());
            if (QFileInfo::exists(guess)) {
                QUrl local = QUrl::fromLocalFile(guess);
                if (url.hasFragment()) {
                    local.setFragment(url.fragment());
                }
                navigateToUrl(local);
            }
        }
    }
}

void RoomApiHelpPanel::onClose()
{
    hide();
    emit closeRequested();
}

bool RoomApiHelpPanel::urlAllowed(const QUrl &url) const
{
    if (!url.isValid()) {
        return false;
    }
    if (url.isRelative() || url.scheme().isEmpty()) {
        return true;
    }
    if (url.scheme() != QLatin1String("file") && !url.isLocalFile()) {
        return false;
    }
    const QString path = url.isLocalFile() ? url.toLocalFile() : url.path();
    if (path.isEmpty()) {
        return true; // fragment-only
    }
    const QString abs = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    const QString cmlHelp = RoomApiDocIndex::resolveCmlHelpFile();
    if (!cmlHelp.isEmpty()) {
        const QString cmlAbs = QDir::cleanPath(QFileInfo(cmlHelp).absoluteFilePath());
#if defined(Q_OS_WIN)
        if (abs.compare(cmlAbs, Qt::CaseInsensitive) == 0) {
            return true;
        }
#else
        if (abs == cmlAbs) {
            return true;
        }
#endif
    }
    if (m_index.docsRoot().isEmpty()) {
        return false;
    }
    const QString root = QDir::cleanPath(QFileInfo(m_index.docsRoot()).absoluteFilePath());
#if defined(Q_OS_WIN)
    return abs.compare(root, Qt::CaseInsensitive) == 0
           || abs.startsWith(root + QLatin1Char('/'), Qt::CaseInsensitive)
           || abs.startsWith(root + QLatin1Char('\\'), Qt::CaseInsensitive);
#else
    return abs == root || abs.startsWith(root + QLatin1Char('/'));
#endif
}

void RoomApiHelpPanel::updateNavButtons()
{
    if (!m_btnBack || !m_btnForward) {
        return;
    }
    m_btnBack->setEnabled(m_historyIndex > 0);
    m_btnForward->setEnabled(m_historyIndex >= 0 && m_historyIndex + 1 < m_history.size());
}
