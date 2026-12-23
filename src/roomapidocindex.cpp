#include "roomapidocindex.h"

#include "room_python_path.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>

namespace {

QString stripHtmlTags(QString s)
{
    s.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QString());
    s.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    s.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    s.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    s.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    s.replace(QStringLiteral("&mdash;"), QStringLiteral("—"));
    s.replace(QStringLiteral("&rarr;"), QStringLiteral("→"));
    s.replace(QStringLiteral("&hellip;"), QStringLiteral("…"));
    s.replace(QStringLiteral("&rsquo;"), QStringLiteral("'"));
    s.replace(QStringLiteral("&middot;"), QStringLiteral("·"));
    return s.simplified();
}

QString bareSymbol(QString text)
{
    text = stripHtmlTags(text);
    // Prefer last dotted segment: Database.open(path) → open
    const int slash = text.lastIndexOf(QLatin1Char('/'));
    if (slash >= 0) {
        text = text.mid(slash + 1).trimmed();
    }
    // Take first identifier-like token before '(' or whitespace
    static const QRegularExpression re(
        QStringLiteral(R"(([A-Za-z_][A-Za-z0-9_]*))"));
    const auto m = re.match(text);
    if (!m.hasMatch()) {
        return {};
    }
    // If "Database.open" style without slash preference already applied
    const QString full = text;
    const int dot = full.lastIndexOf(QLatin1Char('.'));
    if (dot > 0) {
        const QString after = full.mid(dot + 1);
        const auto m2 = re.match(after);
        if (m2.hasMatch()) {
            return m2.captured(1);
        }
    }
    return m.captured(1);
}

bool looksLikeDocsHtml(const QString &dir)
{
    return QFileInfo::exists(QDir(dir).filePath(QStringLiteral("python.html")));
}

QString docsRootFromRoomPackage(const QString &packageDir)
{
    if (packageDir.isEmpty()) {
        return {};
    }
    const QDir pkg(packageDir);
    // Door portable: …/dist-bundle/python → …/dist-bundle/docs/room-html
    // Room checkout: …/Room/python → …/Room/docs/html
    const QStringList relatives = {
        QStringLiteral("../docs/room-html"),
        QStringLiteral("../docs/html"),
        QStringLiteral("docs/room-html"),
        QStringLiteral("docs/html"),
    };
    for (const QString &rel : relatives) {
        const QString cand = QFileInfo(pkg.filePath(rel)).absoluteFilePath();
        if (looksLikeDocsHtml(cand)) {
            return cand;
        }
    }
    return {};
}

} // namespace

QString RoomApiDocIndex::resolveDocsRoot(const QString &appDirHint)
{
    const QString appDir =
        appDirHint.isEmpty() ? QCoreApplication::applicationDirPath() : appDirHint;

    // 1) From configured / discovered Room package
    const QString pkg = resolveRoomPackageDir(appDir);
    const QString fromPkg = docsRootFromRoomPackage(pkg);
    if (!fromPkg.isEmpty()) {
        return fromPkg;
    }

    // Tools/RoomPath may point at checkout / python dir without a valid package dir
    const QString configured = configuredRoomPathFromSettings();
    if (!configured.isEmpty()) {
        const QFileInfo fi(configured);
        if (fi.exists()) {
            const QString abs = fi.absoluteFilePath();
            const QStringList tryDirs = {
                QDir(abs).filePath(QStringLiteral("docs/room-html")),
                QDir(abs).filePath(QStringLiteral("docs/html")),
                QFileInfo(QDir(abs).filePath(QStringLiteral("../docs/room-html"))).absoluteFilePath(),
                QFileInfo(QDir(abs).filePath(QStringLiteral("../docs/html"))).absoluteFilePath(),
                QFileInfo(QDir(abs).filePath(QStringLiteral("../../docs/room-html"))).absoluteFilePath(),
                QFileInfo(QDir(abs).filePath(QStringLiteral("../../docs/html"))).absoluteFilePath(),
            };
            for (const QString &d : tryDirs) {
                if (looksLikeDocsHtml(d)) {
                    return QFileInfo(d).absoluteFilePath();
                }
            }
        }
    }

    // 2) Walk up for sibling / .deps Room + portable bundle docs
    QDir walk(appDir);
    for (int i = 0; i < 8; ++i) {
        const QStringList candidates = {
            // Portable Linux: door in …/bin → …/docs/room-html
            walk.filePath(QStringLiteral("docs/room-html")),
            QFileInfo(walk.filePath(QStringLiteral("../docs/room-html"))).absoluteFilePath(),
            walk.filePath(QStringLiteral("docs/html")),
            QFileInfo(walk.filePath(QStringLiteral("../docs/html"))).absoluteFilePath(),
            walk.filePath(QStringLiteral("Room/docs/html")),
            QFileInfo(walk.filePath(QStringLiteral("../Room/docs/html"))).absoluteFilePath(),
            walk.filePath(QStringLiteral(".deps/Room/docs/html")),
        };
        for (const QString &c : candidates) {
            if (looksLikeDocsHtml(c)) {
                return QFileInfo(c).absoluteFilePath();
            }
        }
        if (!walk.cdUp()) {
            break;
        }
    }

    return {};
}

QString RoomApiDocIndex::resolveCmlHelpFile(const QString &appDirHint)
{
    const QString appDir =
        appDirHint.isEmpty() ? QCoreApplication::applicationDirPath() : appDirHint;
    QDir walk(appDir);
    for (int i = 0; i < 8; ++i) {
        const QString candidate = walk.filePath(QStringLiteral("docs/cml/command_line.html"));
        if (QFileInfo::exists(candidate)) {
            return QFileInfo(candidate).absoluteFilePath();
        }
        if (!walk.cdUp()) {
            break;
        }
    }
    return {};
}

void RoomApiDocIndex::clear()
{
    m_entries.clear();
    m_docsRoot.clear();
    m_loaded = false;
}

void RoomApiDocIndex::addEntry(const Entry &entry)
{
    if (entry.name.isEmpty() || entry.file.isEmpty()) {
        return;
    }
    m_entries.append(entry);
}

void RoomApiDocIndex::addSeedEntries()
{
    const QString cmlHelp = resolveCmlHelpFile();
    const QString cmlFile = cmlHelp.isEmpty() ? QStringLiteral("python.html") : cmlHelp;
    const Entry seeds[] = {
        {QStringLiteral("room"), QStringLiteral("room"), QStringLiteral("python.html"),
         {}, QStringLiteral("ROOM Python package (import room)")},
        {QStringLiteral("load"), QStringLiteral("load(path)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("load"),
         QStringLiteral("Door Command Line: run a script in this session")},
        {QStringLiteral("define"), QStringLiteral("define(library, path)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("define"),
         QStringLiteral("Door Command Line: register a view in the open project")},
        {QStringLiteral("undefine"), QStringLiteral("undefine(library, path)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("undefine"),
         QStringLiteral("Door Command Line: drop a view registration")},
        {QStringLiteral("get_path"), QStringLiteral("get_path()"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("get_path"),
         QStringLiteral("Door Command Line: path of the selected view, cell, or library")},
        {QStringLiteral("select"), QStringLiteral("select(library, cell=\"\", view=\"\")"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("select"),
         QStringLiteral("Door Command Line: select a library, cell, or view")},
        {QStringLiteral("copy_cell"), QStringLiteral("copy_cell(library, cell)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("copy"),
         QStringLiteral("Door Command Line: put a cell on the copy buffer")},
        {QStringLiteral("copy_library"), QStringLiteral("copy_library(library)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("copy"),
         QStringLiteral("Door Command Line: put a library on the copy buffer")},
        {QStringLiteral("copy_view"), QStringLiteral("copy_view(library, cell, view)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("copy"),
         QStringLiteral("Door Command Line: put a view on the copy buffer")},
        {QStringLiteral("paste_cell"), QStringLiteral("paste_cell(cell, library, replace=False)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("paste"),
         QStringLiteral("Door Command Line: paste the copied cell into a library")},
        {QStringLiteral("paste_library"), QStringLiteral("paste_library(library, new_name=\"\")"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("paste"),
         QStringLiteral("Door Command Line: paste a copied library")},
        {QStringLiteral("paste_view"), QStringLiteral("paste_view(library, cell, replace=False)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("paste"),
         QStringLiteral("Door Command Line: paste the copied view into a cell")},
        {QStringLiteral("delete_cell"), QStringLiteral("delete_cell(library, cell, delete_files=True)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("delete"),
         QStringLiteral("Door Command Line: remove a cell from the project")},
        {QStringLiteral("delete_library"), QStringLiteral("delete_library(library, delete_files=True)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("delete"),
         QStringLiteral("Door Command Line: remove a library from the project")},
        {QStringLiteral("delete_view"), QStringLiteral("delete_view(library, cell, view, delete_files=True)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("delete"),
         QStringLiteral("Door Command Line: remove a view from the project")},
        {QStringLiteral("rename_library"), QStringLiteral("rename_library(library, new_name)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("rename_library"),
         QStringLiteral("Door Command Line: rename a library")},
        {QStringLiteral("rename_cell"), QStringLiteral("rename_cell(library, cell, new_name, update_instances=True)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("rename_cell"),
         QStringLiteral("Door Command Line: rename a cell")},
        {QStringLiteral("rename_view"), QStringLiteral("rename_view(library, cell, view, new_name)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("rename_view"),
         QStringLiteral("Door Command Line: rename a view")},
        {QStringLiteral("create_library"), QStringLiteral("create_library(library, path)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("create"),
         QStringLiteral("Door Command Line: create and register a library")},
        {QStringLiteral("create_cell"), QStringLiteral("create_cell(library, cell)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("create"),
         QStringLiteral("Door Command Line: create a cell folder")},
        {QStringLiteral("create_view"), QStringLiteral("create_view(library, cell, view)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("create"),
         QStringLiteral("Door Command Line: create a cell view")},
        {QStringLiteral("replay"), QStringLiteral("replay(path)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("replay"),
         QStringLiteral("Door Command Line: replay command lines from a door.log file")},
        {QStringLiteral("category_create"), QStringLiteral("category_create(library, name)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("category"),
         QStringLiteral("Door Command Line: create a category")},
        {QStringLiteral("category_set_cells"), QStringLiteral("category_set_cells(library, category, cells)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("category"),
         QStringLiteral("Door Command Line: set category cells")},
        {QStringLiteral("category_rename"), QStringLiteral("category_rename(library, category, new_name)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("category"),
         QStringLiteral("Door Command Line: rename a category")},
        {QStringLiteral("category_delete"), QStringLiteral("category_delete(library, category, delete_files=True)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("category"),
         QStringLiteral("Door Command Line: delete a category")},
        {QStringLiteral("hierarchy_walk"), QStringLiteral("hierarchy_walk(library, cell, view=\"\", skip_libraries=[])"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("hierarchy_walk"),
         QStringLiteral("Door Command Line: walk ROOM hierarchy")},
        {QStringLiteral("copy_wizard"), QStringLiteral("copy_wizard(mode, library, dest_library, ...)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("copy_wizard"),
         QStringLiteral("Door Command Line: copy wizard")},
        {QStringLiteral("change_references"), QStringLiteral("change_references(library, from_cell, to_cell)"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("change_references"),
         QStringLiteral("Door Command Line: retarget ROOM instance masters")},
        {QStringLiteral("delete_by_view"), QStringLiteral("delete_by_view(library, cell_filter=\"\", view_filter=\"\")"), cmlFile,
         cmlHelp.isEmpty() ? QString() : QStringLiteral("delete_by_view"),
         QStringLiteral("Door Command Line: delete matching views")},
        {QStringLiteral("open"), QStringLiteral("room.open(path)"), QStringLiteral("python_database.html"),
         QStringLiteral("open"), QStringLiteral("Load a .room file")},
        {QStringLiteral("create"), QStringLiteral("room.create()"), QStringLiteral("python_database.html"),
         QStringLiteral("create"), QStringLiteral("Empty in-memory database")},
    };
    for (const Entry &e : seeds) {
        addEntry(e);
    }
}

void RoomApiDocIndex::indexHtmlFile(const QString &fileName, const QString &html)
{
    // Page title / h1 class names
    static const QRegularExpression h1Re(
        QStringLiteral(R"regex(<h1[^>]*>(.*?)</h1>)regex"),
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    const auto h1 = h1Re.match(html);
    if (h1.hasMatch()) {
        const QString title = stripHtmlTags(h1.captured(1));
        QString name = title;
        name.replace(QRegularExpression(QStringLiteral("\\s+Class.*"), QRegularExpression::CaseInsensitiveOption),
                     QString());
        name = bareSymbol(name);
        if (!name.isEmpty()) {
            Entry e;
            e.name = name;
            e.display = title;
            e.file = fileName;
            e.snippet = QStringLiteral("Class / page");
            addEntry(e);
        }
    }

    // id= anchors on headings and fn-blocks
    static const QRegularExpression idRe(
        QStringLiteral(R"regex(<(?:h[1-6]|div)[^>]*\bid=["']([^"']+)["'][^>]*>)regex"),
        QRegularExpression::CaseInsensitiveOption);
    auto it = idRe.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString id = m.captured(1);
        if (id.isEmpty() || id == QLatin1String("details") || id == QLatin1String("methods")
            || id == QLatin1String("attributes") || id == QLatin1String("factories")) {
            continue;
        }
        Entry e;
        e.name = bareSymbol(id);
        if (e.name.isEmpty()) {
            e.name = id;
        }
        e.display = id;
        e.file = fileName;
        e.fragment = id;
        e.snippet = fileName;
        addEntry(e);
    }

    // memlist: <a href="#frag"><code>…</code></a> … <td>desc</td>
    static const QRegularExpression memRe(
        QStringLiteral(
            R"regex(<a\s+href=["']#([^"']+)["'][^>]*>\s*<code>(.*?)</code>\s*</a>\s*</td>\s*<td>(.*?)</td>)regex"),
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    auto mit = memRe.globalMatch(html);
    while (mit.hasNext()) {
        const auto m = mit.next();
        const QString frag = m.captured(1);
        const QString code = stripHtmlTags(m.captured(2));
        const QString desc = stripHtmlTags(m.captured(3));
        Entry e;
        e.name = bareSymbol(code);
        if (e.name.isEmpty()) {
            e.name = bareSymbol(frag);
        }
        if (e.name.isEmpty()) {
            continue;
        }
        e.display = code;
        e.file = fileName;
        e.fragment = frag;
        e.snippet = desc;
        addEntry(e);
    }

    // fn-block titles
    static const QRegularExpression fnRe(
        QStringLiteral(
            R"regex(<div\s+class=["']fn-block["']\s+id=["']([^"']+)["'][^>]*>\s*<h3[^>]*>(.*?)</h3>\s*<p[^>]*>(.*?)</p>)regex"),
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    auto fit = fnRe.globalMatch(html);
    while (fit.hasNext()) {
        const auto m = fit.next();
        Entry e;
        e.fragment = m.captured(1);
        e.display = stripHtmlTags(m.captured(2));
        e.snippet = stripHtmlTags(m.captured(3));
        e.file = fileName;
        e.name = bareSymbol(e.display);
        if (e.name.isEmpty()) {
            e.name = bareSymbol(e.fragment);
        }
        if (!e.name.isEmpty()) {
            addEntry(e);
        }
    }
}

bool RoomApiDocIndex::load(const QString &docsRoot)
{
    clear();
    if (docsRoot.isEmpty() || !looksLikeDocsHtml(docsRoot)) {
        return false;
    }
    m_docsRoot = QFileInfo(docsRoot).absoluteFilePath();
    addSeedEntries();

    const QDir dir(m_docsRoot);
    const QStringList files = dir.entryList(QStringList() << QStringLiteral("python*.html"),
                                            QDir::Files, QDir::Name);
    for (const QString &fileName : files) {
        QFile f(dir.filePath(fileName));
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        QTextStream in(&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        in.setCodec("UTF-8");
#endif
        const QString html = in.readAll();
        f.close();
        indexHtmlFile(fileName, html);
    }

    m_loaded = !m_entries.isEmpty();
    return m_loaded;
}

QUrl RoomApiDocIndex::homeUrl() const
{
    if (m_docsRoot.isEmpty()) {
        return {};
    }
    return QUrl::fromLocalFile(QDir(m_docsRoot).filePath(QStringLiteral("python.html")));
}

QUrl RoomApiDocIndex::classesUrl() const
{
    if (m_docsRoot.isEmpty()) {
        return {};
    }
    return QUrl::fromLocalFile(QDir(m_docsRoot).filePath(QStringLiteral("python_classes.html")));
}

QUrl RoomApiDocIndex::urlFor(const Entry &entry) const
{
    if (m_docsRoot.isEmpty() || entry.file.isEmpty()) {
        return {};
    }
    const QString filePath = QFileInfo(entry.file).isAbsolute()
                                 ? QFileInfo(entry.file).absoluteFilePath()
                                 : QDir(m_docsRoot).filePath(entry.file);
    QUrl url = QUrl::fromLocalFile(filePath);
    if (!entry.fragment.isEmpty()) {
        url.setFragment(entry.fragment);
    }
    return url;
}

const RoomApiDocIndex::Entry *RoomApiDocIndex::lookup(const QString &symbol) const
{
    const QString raw = symbol.trimmed();
    if (raw.isEmpty()) {
        return nullptr;
    }

    QStringList candidates;
    candidates << raw;
    const int lastDot = raw.lastIndexOf(QLatin1Char('.'));
    if (lastDot > 0) {
        candidates << raw.mid(lastDot + 1);
    }
    // room.open → also try open
    if (raw.startsWith(QLatin1String("room."))) {
        candidates << raw.mid(5);
    }

    for (const QString &cand : candidates) {
        for (const Entry &e : m_entries) {
            if (e.name.compare(cand, Qt::CaseInsensitive) == 0
                || e.display.compare(cand, Qt::CaseInsensitive) == 0) {
                return &e;
            }
        }
        for (const Entry &e : m_entries) {
            if (e.display.contains(cand, Qt::CaseInsensitive)
                && (e.display.startsWith(cand, Qt::CaseInsensitive)
                    || e.display.contains(QLatin1Char('.') + cand)
                    || e.fragment.compare(cand, Qt::CaseInsensitive) == 0)) {
                return &e;
            }
        }
    }
    return nullptr;
}

QVector<RoomApiDocIndex::Entry> RoomApiDocIndex::search(const QString &query, int limit) const
{
    QVector<Entry> hits;
    const QString q = query.trimmed();
    if (q.isEmpty()) {
        return hits;
    }
    QSet<QString> seen;
    auto consider = [&](const Entry &e, int rank) {
        Q_UNUSED(rank);
        const QString key = e.file + QLatin1Char('#') + e.fragment + QLatin1Char('|') + e.display;
        if (seen.contains(key)) {
            return;
        }
        seen.insert(key);
        hits.append(e);
    };

    // Prefer name prefix, then display contains, then snippet
    for (const Entry &e : m_entries) {
        if (e.name.startsWith(q, Qt::CaseInsensitive)) {
            consider(e, 0);
        }
        if (hits.size() >= limit) {
            return hits;
        }
    }
    for (const Entry &e : m_entries) {
        if (e.display.contains(q, Qt::CaseInsensitive) || e.fragment.contains(q, Qt::CaseInsensitive)) {
            consider(e, 1);
        }
        if (hits.size() >= limit) {
            return hits;
        }
    }
    for (const Entry &e : m_entries) {
        if (e.snippet.contains(q, Qt::CaseInsensitive)) {
            consider(e, 2);
        }
        if (hits.size() >= limit) {
            return hits;
        }
    }
    return hits;
}

QStringList RoomApiDocIndex::allSymbols() const
{
    QSet<QString> uniq;
    QStringList out;
    for (const Entry &e : m_entries) {
        if (e.name.isEmpty() || uniq.contains(e.name)) {
            continue;
        }
        uniq.insert(e.name);
        out << e.name;
    }
    out.sort(Qt::CaseInsensitive);
    return out;
}
