#include "mainwindow.h"
#include "property.h"
#include "sessionlog.h"
#include "ui_mainwindow.h"

#include "room/room_path_utils.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QTreeWidgetItem>
#include <QVector>
#include <QVBoxLayout>

#include <exception>

#ifndef LIBMAN_NO_ROOM
#include "database.h"
#include "instance.h"
#include "lib.h"
#endif

namespace {

bool validLmName(const QString &name)
{
    return !name.isEmpty()
        && name != QLatin1String(".")
        && name != QLatin1String("..")
        && !name.contains(QLatin1Char('/'))
        && !name.contains(QLatin1Char('\\'));
}

QString categoryFilePath(const QString &libPath, const QString &name)
{
    return QDir::toNativeSeparators(QDir(libPath).filePath(name + QStringLiteral(".group")));
}

QStringList splitNames(const QString &text)
{
    QStringList names;
    const QStringList parts = text.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QString name = part.trimmed();
        if (!name.isEmpty() && !names.contains(name)) {
            names << name;
        }
    }
    return names;
}

bool matchFilter(const QString &name, const QString &filter)
{
    const QString pattern = filter.trimmed();
    if (pattern.isEmpty()) {
        return true;
    }
    if (pattern.contains(QLatin1Char('*')) || pattern.contains(QLatin1Char('?'))) {
        const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(pattern),
                                    QRegularExpression::CaseInsensitiveOption);
        return re.match(name).hasMatch();
    }
    return name.contains(pattern, Qt::CaseInsensitive);
}

QString pyList(const QStringList &values)
{
    QStringList quoted;
    for (const QString &value : values) {
        quoted << SessionLog::pyQuote(value);
    }
    return QLatin1Char('[') + quoted.join(QStringLiteral(", ")) + QLatin1Char(']');
}

bool isRoomWalkView(const QString &view)
{
    const QString name = view.trimmed().toLower();
    return name == QLatin1String("schematic")
        || name == QLatin1String("layout")
        || name == QLatin1String("symbol");
}

} // namespace

QStringList MainWindow::lmJsonStringList(const QJsonObject &cmd, const char *key)
{
    const QJsonValue value = cmd.value(QLatin1String(key));
    if (value.isArray()) {
        QStringList names;
        const QJsonArray array = value.toArray();
        for (const QJsonValue &item : array) {
            const QString name = item.toString().trimmed();
            if (!name.isEmpty() && !names.contains(name)) {
                names << name;
            }
        }
        return names;
    }
    return splitNames(value.toString());
}

bool MainWindow::lmCategoryCreate(const QString &library, const QString &name, QString *errorOut)
{
    if (library.isEmpty() || name.isEmpty()) {
        return lmFail(errorOut, tr("category_create() needs a library and a category name."));
    }
    if (!validLmName(name)) {
        return lmFail(errorOut, tr("Category name must not contain path separators."));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    const QString libPath = getLibraryPath(library);
    if (libPath.isEmpty() || !QFileInfo(libPath).isDir()) {
        return lmFail(errorOut, tr("Library path does not exist for '%1'.").arg(library));
    }
    const QString path = categoryFilePath(libPath, name);
    if (QFileInfo::exists(path)) {
        return lmFail(errorOut, tr("Category '%1' already exists in library '%2'.").arg(name, library));
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return lmFail(errorOut, tr("Failed to create category file:\n%1").arg(path));
    }
    file.close();
    if (getCurrentLibraryName() == library) {
        loadCategories(libPath);
    }
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("category_create(%1, %2)")
                         .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(name)));
    }
    info(tr("Created category '%1'.").arg(name), false);
    return true;
}

bool MainWindow::lmCategorySetCells(const QString &library,
                                    const QString &category,
                                    const QStringList &cells,
                                    QString *errorOut)
{
    if (library.isEmpty() || category.isEmpty()) {
        return lmFail(errorOut, tr("category_set_cells() needs a library and a category."));
    }
    if (!validLmName(category)) {
        return lmFail(errorOut, tr("Category name must not contain path separators."));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    const QString libPath = getLibraryPath(library);
    if (libPath.isEmpty() || !QFileInfo(libPath).isDir()) {
        return lmFail(errorOut, tr("Library path does not exist for '%1'.").arg(library));
    }
    const QString path = categoryFilePath(libPath, category);
    if (!QFileInfo::exists(path) && !lmCategoryCreate(library, category, errorOut)) {
        return false;
    }

    QStringList unique;
    for (const QString &cell : cells) {
        const QString name = cell.trimmed();
        if (name.isEmpty()) {
            continue;
        }
        if (!validLmName(name)) {
            return lmFail(errorOut, tr("Cell name must not contain path separators."));
        }
        if (!unique.contains(name)) {
            unique << name;
        }
    }
    unique.sort(Qt::CaseInsensitive);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return lmFail(errorOut, tr("Failed to write category file:\n%1").arg(path));
    }
    QTextStream out(&file);
    for (const QString &cell : unique) {
        out << cell << QLatin1Char('\n');
    }
    file.close();

    if (getCurrentLibraryName() == library) {
        loadCategories(libPath);
        const QList<QTreeWidgetItem *> items = m_ui->listCategories->findItems(category, Qt::MatchExactly);
        if (!items.isEmpty()) {
            m_ui->listCategories->setCurrentItem(items.first());
            on_listCategories_itemClicked(items.first());
        }
    }
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("category_set_cells(%1, %2, %3)")
                         .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(category), pyList(unique)));
    }
    info(tr("Category '%1' now has %2 cell(s).").arg(category).arg(unique.size()), false);
    return true;
}

bool MainWindow::lmCategoryRename(const QString &library,
                                  const QString &category,
                                  const QString &newName,
                                  QString *errorOut)
{
    if (library.isEmpty() || category.isEmpty() || newName.isEmpty()) {
        return lmFail(errorOut, tr("category_rename() needs a library, the current name, and the new name."));
    }
    if (!validLmName(category) || !validLmName(newName)) {
        return lmFail(errorOut, tr("Category name must not contain path separators."));
    }
    if (category == newName) {
        return lmFail(errorOut, tr("Category '%1' already has that name.").arg(category));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    const QString libPath = getLibraryPath(library);
    const QString oldPath = categoryFilePath(libPath, category);
    const QString newPath = categoryFilePath(libPath, newName);
    if (!QFileInfo::exists(oldPath)) {
        return lmFail(errorOut, tr("Category '%1' was not found in library '%2'.").arg(category, library));
    }
    if (QFileInfo::exists(newPath)) {
        return lmFail(errorOut, tr("Category '%1' already exists in library '%2'.").arg(newName, library));
    }
    if (!QFile::rename(oldPath, newPath)) {
        return lmFail(errorOut, tr("Failed to rename category file:\n%1").arg(oldPath));
    }
    if (getCurrentLibraryName() == library) {
        loadCategories(libPath);
    }
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("category_rename(%1, %2, %3)")
                         .arg(SessionLog::pyQuote(library),
                              SessionLog::pyQuote(category),
                              SessionLog::pyQuote(newName)));
    }
    info(tr("Category '%1' renamed to '%2'.").arg(category, newName), false);
    return true;
}

bool MainWindow::lmCategoryDelete(const QString &library,
                                  const QString &category,
                                  bool deleteFiles,
                                  QString *errorOut)
{
    if (library.isEmpty() || category.isEmpty()) {
        return lmFail(errorOut, tr("category_delete() needs a library and a category."));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    const QString libPath = getLibraryPath(library);
    const QString path = categoryFilePath(libPath, category);
    if (!QFileInfo::exists(path)) {
        return lmFail(errorOut, tr("Category '%1' was not found in library '%2'.").arg(category, library));
    }
    if (deleteFiles && !QFile::remove(path)) {
        return lmFail(errorOut, tr("Failed to delete category file:\n%1").arg(path));
    }
    if (getCurrentLibraryName() == library) {
        loadCategories(libPath);
        loadGroups(library);
    }
    if (!m_lmCommandFromConsole) {
        if (deleteFiles) {
            logLmCommand(QStringLiteral("category_delete(%1, %2)")
                             .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(category)));
        } else {
            logLmCommand(QStringLiteral("category_delete(%1, %2, False)")
                             .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(category)));
        }
    }
    info(tr("Deleted category '%1'.").arg(category), false);
    return true;
}

QString MainWindow::lmRoomWalkPath(const QString &library, const QString &cell, const QString &view) const
{
    const QString libRoot = getLibraryPath(library);
    if (libRoot.isEmpty() || cell.isEmpty() || view.isEmpty()) {
        return QString();
    }
    const QString cellDir = QDir(libRoot).filePath(cell);
    const QString nested = roomViewFilePath(QFileInfo(cellDir).isDir() ? cellDir : libRoot, cell, view);
    if (QFileInfo::exists(nested)) {
        return QDir::toNativeSeparators(nested);
    }
    const QString flat = roomViewFilePath(libRoot, cell, view);
    if (QFileInfo::exists(flat)) {
        return QDir::toNativeSeparators(flat);
    }
    return QString();
}

QString MainWindow::lmResolveMasterLibrary(const QString &fromLibrary, const QString &cellName) const
{
    auto hasCell = [this](const QString &library, const QString &cell) {
        if (library.isEmpty() || cell.isEmpty()) {
            return false;
        }
        if (discoverCellNamesFromDisk(library).contains(cell)) {
            return true;
        }
        const QString root = getLibraryPath(library);
        return !root.isEmpty() && QFileInfo(QDir(root).filePath(cell)).isDir();
    };

    if (hasCell(fromLibrary, cellName)) {
        return fromLibrary;
    }
    for (const QString &tech : getTechLibraryAttachList(fromLibrary)) {
        if (hasCell(tech, cellName)) {
            return tech;
        }
        for (const DoorPdkInfo &pdk : m_loadedPdks) {
            if (pdk.name.compare(tech, Qt::CaseInsensitive) != 0) {
                continue;
            }
            for (const DoorPdkLibrary &member : pdk.libraries) {
                if (hasCell(member.name, cellName)) {
                    return member.name;
                }
            }
        }
    }
    for (const DoorPdkInfo &pdk : m_loadedPdks) {
        for (const DoorPdkLibrary &member : pdk.libraries) {
            if (hasCell(member.name, cellName)) {
                return member.name;
            }
        }
    }
    return QString();
}

bool MainWindow::collectHierarchyWalk(const QString &library,
                                     const QString &cell,
                                     const QString &view,
                                     const QStringList &skipLibraries,
                                     QStringList *keptOut,
                                     QStringList *skippedOut,
                                     QString *startViewOut,
                                     QString *errorOut)
{
    if (library.isEmpty() || cell.isEmpty()) {
        return lmFail(errorOut, tr("hierarchy_walk() needs a library and a cell."));
    }

    QSet<QString> skip;
    for (const QString &name : skipLibraries) {
        skip.insert(name.trimmed());
    }
    const QSet<QString> pdkMembers = pdkMemberLibraryNames();
    for (const QString &name : pdkMembers) {
        skip.insert(name);
    }

    QString startView = view.trimmed().toLower();
    if (startView.isEmpty()) {
        if (!lmRoomWalkPath(library, cell, QStringLiteral("schematic")).isEmpty()) {
            startView = QStringLiteral("schematic");
        } else if (!lmRoomWalkPath(library, cell, QStringLiteral("layout")).isEmpty()) {
            startView = QStringLiteral("layout");
        } else if (!lmRoomWalkPath(library, cell, QStringLiteral("symbol")).isEmpty()) {
            startView = QStringLiteral("symbol");
        } else {
            startView = QStringLiteral("layout");
        }
    }
    if (startViewOut) {
        *startViewOut = startView;
    }

    struct Node {
        QString library;
        QString cell;
        QString view;
    };
    QVector<Node> pending;
    pending.append({library, cell, startView});
    QSet<QString> visited;
    QStringList kept;
    QStringList skipped;
    QStringList nonWalkable;
    QStringList unresolved;

    auto mark = [](QStringList *out, const QString &line) {
        if (!out->contains(line)) {
            *out << line;
        }
    };

    while (!pending.isEmpty()) {
        const Node node = pending.takeFirst();
        const QString key = node.library + QLatin1Char('/') + node.cell + QLatin1Char('/') + node.view;
        if (visited.contains(key)) {
            continue;
        }
        visited.insert(key);

        const bool skipLib = skip.contains(node.library) && node.library != library;
        if (skipLib) {
            mark(&skipped, node.library + QLatin1Char('/') + node.cell
                               + (pdkMembers.contains(node.library) ? QStringLiteral(" (PDK)") : QString()));
            continue;
        }

        const QString roomPath = lmRoomWalkPath(node.library, node.cell, node.view);
        if (roomPath.isEmpty()) {
            const QString native = getViewPath(node.library, node.cell, node.view);
            if (!native.isEmpty() && QFileInfo::exists(native)) {
                mark(&nonWalkable, node.library + QLatin1Char('/') + node.cell + QLatin1Char('/') + node.view);
                mark(&kept, node.library + QLatin1Char('/') + node.cell + QLatin1Char('/') + node.view);
            } else if (node.library == library && node.cell == cell) {
                return lmFail(errorOut, tr("No view '%1' for %2/%3.").arg(node.view, node.library, node.cell));
            }
            continue;
        }

        mark(&kept, node.library + QLatin1Char('/') + node.cell + QLatin1Char('/') + node.view);

#ifdef LIBMAN_NO_ROOM
        Q_UNUSED(roomPath);
#else
        try {
            const room::Database db = room::Database::loadFromFile(roomPath.toStdString());
            for (const room::Cell &designCell : db.lib().cells()) {
                for (const room::CellContent &content : designCell.contents()) {
                    for (const room::Instance &instance : content.block().instances()) {
                        const QString master = QString::fromStdString(instance.cellName()).trimmed();
                        if (master.isEmpty()) {
                            continue;
                        }
                        const QString masterLib = lmResolveMasterLibrary(node.library, master);
                        if (masterLib.isEmpty()) {
                            mark(&unresolved, master);
                            continue;
                        }
                        QString nextView = node.view;
                        if (lmRoomWalkPath(masterLib, master, nextView).isEmpty()) {
                            if (!lmRoomWalkPath(masterLib, master, QStringLiteral("schematic")).isEmpty()) {
                                nextView = QStringLiteral("schematic");
                            } else if (!lmRoomWalkPath(masterLib, master, QStringLiteral("layout")).isEmpty()) {
                                nextView = QStringLiteral("layout");
                            } else if (!lmRoomWalkPath(masterLib, master, QStringLiteral("symbol")).isEmpty()) {
                                nextView = QStringLiteral("symbol");
                            }
                        }
                        pending.append({masterLib, master, nextView});
                    }
                }
            }
        } catch (const std::exception &ex) {
            return lmFail(errorOut, tr("Failed to walk %1: %2")
                                        .arg(roomPath, QString::fromUtf8(ex.what())));
        }
#endif
    }

    if (keptOut) {
        *keptOut = kept;
    }
    if (skippedOut) {
        *skippedOut = skipped;
    }

    info(tr("Hierarchy %1/%2/%3").arg(library, cell, startView), false);
    for (const QString &line : kept) {
        info(QStringLiteral("  ") + line, false);
    }
    info(tr("Skipped libraries:"), false);
    if (skipped.isEmpty()) {
        info(QStringLiteral("  (none)"), false);
    } else {
        for (const QString &line : skipped) {
            info(QStringLiteral("  ") + line, false);
        }
    }
    if (!nonWalkable.isEmpty()) {
        info(tr("Non-walkable native views:"), false);
        for (const QString &line : nonWalkable) {
            info(QStringLiteral("  ") + line, false);
        }
    }
    if (!unresolved.isEmpty()) {
        info(tr("Unresolved masters: %1").arg(unresolved.join(QStringLiteral(", "))), false);
    }
    return true;
}

bool MainWindow::lmHierarchyWalk(const QString &library,
                                 const QString &cell,
                                 const QString &view,
                                 const QStringList &skipLibraries,
                                 QString *errorOut)
{
    if (!collectHierarchyWalk(library, cell, view, skipLibraries, nullptr, nullptr, nullptr, errorOut)) {
        return false;
    }
    if (!m_lmCommandFromConsole) {
        if (skipLibraries.isEmpty() && view.trimmed().isEmpty()) {
            logLmCommand(QStringLiteral("hierarchy_walk(%1, %2)")
                             .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(cell)));
        } else {
            logLmCommand(QStringLiteral("hierarchy_walk(%1, %2, %3, %4)")
                             .arg(SessionLog::pyQuote(library),
                                  SessionLog::pyQuote(cell),
                                  SessionLog::pyQuote(view),
                                  pyList(skipLibraries)));
        }
    }
    return true;
}

bool MainWindow::rewriteRoomInstanceMasters(const QString &library,
                                            const QMap<QString, QString> &mapping,
                                            const QStringList &onlyFiles,
                                            QString *errorOut)
{
#ifdef LIBMAN_NO_ROOM
    Q_UNUSED(library);
    Q_UNUSED(mapping);
    Q_UNUSED(onlyFiles);
    Q_UNUSED(errorOut);
    info(tr("ROOM instance update skipped: this build has no ROOM."), false);
    return true;
#else
    if (mapping.isEmpty()) {
        return true;
    }
    QStringList roomFiles = onlyFiles;
    if (roomFiles.isEmpty()) {
        const QString libPath = getLibraryPath(library);
        if (libPath.isEmpty()) {
            return true;
        }
        QDirIterator it(libPath, QStringList() << QStringLiteral("*.room"), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QString groupName;
            QString viewName;
            if (!resolveCellViewFromPath(path, &groupName, &viewName) || !isRoomWalkView(viewName)) {
                continue;
            }
            roomFiles << path;
        }
    }

    for (const QString &roomPath : roomFiles) {
        if (!roomPath.endsWith(QStringLiteral(".room"), Qt::CaseInsensitive) || !QFileInfo::exists(roomPath)) {
            continue;
        }
        try {
            room::Database db = room::Database::loadFromFile(roomPath.toStdString());
            bool changed = false;
            for (room::Cell &designCell : db.lib().cells()) {
                for (room::CellContent &content : designCell.contents()) {
                    for (room::Instance &instance : content.block().instances()) {
                        const QString master = QString::fromStdString(instance.cellName());
                        if (mapping.contains(master) && mapping.value(master) != master) {
                            instance.setCellName(mapping.value(master).toStdString());
                            changed = true;
                        }
                        for (room::Property &prop : instance.properties()) {
                            const QString key = QString::fromStdString(prop.name).trimmed().toLower();
                            if (key != QLatin1String("library") && key != QLatin1String("libname")
                                && key != QLatin1String("lib")) {
                                continue;
                            }
                            const QString value = QString::fromStdString(prop.value);
                            if (mapping.contains(value) && mapping.value(value) != value) {
                                prop.value = mapping.value(value).toStdString();
                                changed = true;
                            }
                        }
                    }
                }
            }
            if (changed) {
                db.saveToFile(roomPath.toStdString(), db.fileView());
            }
        } catch (const std::exception &ex) {
            return lmFail(errorOut, tr("Failed to update instances in %1: %2")
                                        .arg(roomPath, QString::fromUtf8(ex.what())));
        }
    }
    return true;
#endif
}

bool MainWindow::lmChangeReferences(const QString &library,
                                    const QString &fromCell,
                                    const QString &toCell,
                                    QString *errorOut)
{
    if (library.isEmpty() || fromCell.isEmpty() || toCell.isEmpty()) {
        return lmFail(errorOut, tr("change_references() needs a library, the current master, and the new master."));
    }
    if (!validLmName(fromCell) || !validLmName(toCell)) {
        return lmFail(errorOut, tr("Cell name must not contain path separators."));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    QMap<QString, QString> mapping;
    mapping.insert(fromCell, toCell);
    if (!rewriteRoomInstanceMasters(library, mapping, QStringList(), errorOut)) {
        return false;
    }
    reportNativeFilesKeepingCellName(library, fromCell);
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("change_references(%1, %2, %3)")
                         .arg(SessionLog::pyQuote(library),
                              SessionLog::pyQuote(fromCell),
                              SessionLog::pyQuote(toCell)));
    }
    info(tr("References in '%1' changed from '%2' to '%3'.").arg(library, fromCell, toCell), false);
    return true;
}

bool MainWindow::lmCopyOneView(const QString &srcLibrary,
                               const QString &srcCell,
                               const QString &srcView,
                               const QString &destLibrary,
                               const QString &destCell,
                               bool replace,
                               QString *copiedPath,
                               QString *errorOut)
{
    QString srcPath = lmRoomWalkPath(srcLibrary, srcCell, srcView);
    if (srcPath.isEmpty()) {
        srcPath = getViewPath(srcLibrary, srcCell, srcView);
    }
    if (srcPath.isEmpty() || !QFileInfo::exists(srcPath)) {
        return lmFail(errorOut, tr("View '%1' was not found in %2/%3.").arg(srcView, srcLibrary, srcCell));
    }

    const QString destRoot = getLibraryPath(destLibrary);
    QString destCellDir = QDir(destRoot).filePath(destCell);
    if (!QDir().mkpath(destCellDir)) {
        return lmFail(errorOut, tr("Failed to create cell folder:\n%1").arg(destCellDir));
    }

    QString destPath;
    const QFileInfo srcFi(srcPath);
    if (srcFi.isDir()) {
        destPath = QDir(destCellDir).filePath(destCell + QLatin1Char('.') + srcView);
    } else if (srcPath.endsWith(QStringLiteral(".room"), Qt::CaseInsensitive) && isRoomViewName(srcView)) {
        destPath = roomViewFilePath(destCellDir, destCell, srcView);
    } else {
        QString destName = srcFi.fileName();
        if (destName.startsWith(srcCell + QLatin1Char('.'), Qt::CaseInsensitive)) {
            destName = destCell + destName.mid(srcCell.size());
        }
        destPath = QDir(destCellDir).filePath(destName);
    }
    destPath = QDir::toNativeSeparators(QFileInfo(destPath).absoluteFilePath());

    if (QFileInfo::exists(destPath)) {
        if (!replace) {
            return lmFail(errorOut, tr("Destination already exists:\n%1").arg(destPath));
        }
        if (QFileInfo(destPath).isDir()) {
            removeDir(destPath);
        } else {
            QFile::remove(destPath);
        }
    }
    if (srcFi.isDir()) {
        copyDir(srcPath, destPath);
    } else if (!QFile::copy(srcPath, destPath)) {
        return lmFail(errorOut, tr("Failed to copy:\n%1\nto\n%2").arg(srcPath, destPath));
    }
    if (srcCell != destCell && destPath.endsWith(QStringLiteral(".room"), Qt::CaseInsensitive)) {
        if (!renameRoomCellIdentity(destPath, srcCell, destCell, errorOut)) {
            return false;
        }
    }
    if (copiedPath) {
        *copiedPath = destPath;
    }
    return true;
}

bool MainWindow::lmCopyWizard(const QString &mode,
                              const QString &srcLibrary,
                              const QString &destLibrary,
                              const QString &cell,
                              const QString &view,
                              const QString &newName,
                              const QStringList &views,
                              const QStringList &skipLibraries,
                              const QString &cellFilter,
                              const QString &viewFilter,
                              const QString &updateInstances,
                              bool replace,
                              QString *errorOut)
{
    const QString copyMode = mode.trimmed().toLower();
    if (srcLibrary.isEmpty() || destLibrary.isEmpty()) {
        return lmFail(errorOut, tr("copy_wizard() needs a source library and a destination library."));
    }
    if (copyMode != QLatin1String("simple") && copyMode != QLatin1String("hierarchical")
        && copyMode != QLatin1String("exact") && copyMode != QLatin1String("exact_hierarchy")
        && copyMode != QLatin1String("by_view")) {
        return lmFail(errorOut, tr("copy_wizard() mode must be simple, hierarchical, exact, or by_view."));
    }

    QString destPath = getLibraryPath(destLibrary);
    if (destPath.isEmpty() || !QFileInfo(destPath).isDir()) {
        const QString srcPath = getLibraryPath(srcLibrary);
        if (srcPath.isEmpty()) {
            return lmFail(errorOut, tr("Library path does not exist for '%1'.").arg(srcLibrary));
        }
        destPath = QDir::toNativeSeparators(QDir(QFileInfo(srcPath).absolutePath()).filePath(destLibrary));
        if (!lmCreateLibrary(destLibrary, destPath, errorOut)) {
            return false;
        }
    }
    if (refuseIfPdkLibraryLocked(destLibrary)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(destLibrary);
        }
        return false;
    }

    QSet<QString> skip;
    for (const QString &name : skipLibraries) {
        skip.insert(name.trimmed());
    }
    for (const QString &name : pdkMemberLibraryNames()) {
        skip.insert(name);
    }

    struct CopyItem {
        QString library;
        QString cell;
        QString view;
        QString destCell;
    };
    QVector<CopyItem> items;

    auto addCellViews = [&](const QString &library, const QString &cellName, const QString &destCell,
                            const QStringList &wantedViews) {
        QStringList viewNames = wantedViews;
        if (viewNames.isEmpty()) {
            viewNames = discoverViewNamesFromDisk(library, cellName);
        }
        for (const QString &viewName : viewNames) {
            if (!viewFilter.trimmed().isEmpty() && !matchFilter(viewName, viewFilter)) {
                continue;
            }
            items.append({library, cellName, viewName, destCell});
        }
    };

    if (copyMode == QLatin1String("simple")) {
        if (cell.isEmpty()) {
            return lmFail(errorOut, tr("simple copy_wizard() needs a cell."));
        }
        const QString destCell = newName.trimmed().isEmpty() ? cell : newName.trimmed();
        if (!validLmName(destCell)) {
            return lmFail(errorOut, tr("Cell name must not contain path separators."));
        }
        if (view.trimmed().isEmpty()) {
            addCellViews(srcLibrary, cell, destCell, views);
        } else {
            items.append({srcLibrary, cell, view.trimmed(), destCell});
        }
    } else if (copyMode == QLatin1String("by_view")) {
        const QStringList cells = discoverCellNamesFromDisk(srcLibrary);
        for (const QString &cellName : cells) {
            if (!matchFilter(cellName, cellFilter.isEmpty() ? cell : cellFilter)) {
                continue;
            }
            addCellViews(srcLibrary, cellName, cellName, views);
        }
    } else {
        if (cell.isEmpty()) {
            return lmFail(errorOut, tr("hierarchical copy_wizard() needs a top cell."));
        }
        QStringList kept;
        QString walkError;
        if (!collectHierarchyWalk(srcLibrary, cell, view, skipLibraries, &kept, nullptr, nullptr, &walkError)) {
            return lmFail(errorOut, walkError);
        }
        QSet<QString> exactViews;
        QSet<QString> seenCells;
        QVector<CopyItem> hierCells;
        for (const QString &line : kept) {
            const QStringList parts = line.split(QLatin1Char('/'));
            if (parts.size() < 3) {
                continue;
            }
            const QString cellLibrary = parts.at(0);
            const QString cellName = parts.at(1);
            if (skip.contains(cellLibrary) && cellLibrary != srcLibrary) {
                continue;
            }
            exactViews.insert(cellLibrary + QLatin1Char('/') + cellName + QLatin1Char('/') + parts.at(2));
            const QString cellKey = cellLibrary + QLatin1Char('/') + cellName;
            if (!seenCells.contains(cellKey)) {
                seenCells.insert(cellKey);
                hierCells.append({cellLibrary, cellName, QString(), cellName});
            }
        }

        const bool exact = copyMode == QLatin1String("exact")
            || copyMode == QLatin1String("exact_hierarchy");
        for (const CopyItem &hierCell : hierCells) {
            if (exact) {
                const QStringList discovered = discoverViewNamesFromDisk(hierCell.library, hierCell.cell);
                for (const QString &viewName : discovered) {
                    if (exactViews.contains(hierCell.library + QLatin1Char('/') + hierCell.cell
                                            + QLatin1Char('/') + viewName)) {
                        items.append({hierCell.library, hierCell.cell, viewName, hierCell.cell});
                    }
                }
            } else {
                addCellViews(hierCell.library, hierCell.cell, hierCell.cell, views);
            }
        }
    }

    if (items.isEmpty()) {
        return lmFail(errorOut, tr("copy_wizard() found nothing to copy."));
    }

    QStringList copiedRoom;
    QMap<QString, QString> renameMap;
    for (const CopyItem &item : items) {
        if (skip.contains(item.library) && item.library != srcLibrary) {
            continue;
        }
        QString copied;
        if (!lmCopyOneView(item.library, item.cell, item.view, destLibrary, item.destCell,
                           replace, &copied, errorOut)) {
            return false;
        }
        if (copied.endsWith(QStringLiteral(".room"), Qt::CaseInsensitive)) {
            copiedRoom << copied;
        }
        if (item.cell != item.destCell) {
            renameMap.insert(item.cell, item.destCell);
        }
        info(tr("Copied %1/%2/%3 to %4/%5")
                 .arg(item.library, item.cell, item.view, destLibrary, item.destCell),
             false);
    }

    const QString updateMode = updateInstances.trimmed().toLower();
    if (!renameMap.isEmpty() && updateMode != QLatin1String("none")
        && updateMode != QLatin1String("false")) {
        const QStringList files = (updateMode == QLatin1String("entire_library"))
            ? QStringList()
            : copiedRoom;
        if (!rewriteRoomInstanceMasters(destLibrary, renameMap, files, errorOut)) {
            return false;
        }
    } else if (updateMode == QLatin1String("entire_library") && !renameMap.isEmpty()) {
        if (!rewriteRoomInstanceMasters(destLibrary, renameMap, QStringList(), errorOut)) {
            return false;
        }
    }

    if (getCurrentLibraryName() == destLibrary) {
        loadGroups(destLibrary);
    }
    if (!m_currentProjFile.isEmpty()) {
        saveProjectFileQuiet(m_currentProjFile);
    }

    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("copy_wizard(%1, %2, %3, %4, %5, %6, %7, %8, %9, %10, %11)")
                         .arg(SessionLog::pyQuote(copyMode),
                              SessionLog::pyQuote(srcLibrary),
                              SessionLog::pyQuote(destLibrary),
                              SessionLog::pyQuote(cell),
                              SessionLog::pyQuote(view),
                              SessionLog::pyQuote(newName),
                              pyList(views),
                              pyList(skipLibraries),
                              SessionLog::pyQuote(cellFilter),
                              SessionLog::pyQuote(viewFilter),
                              SessionLog::pyQuote(updateInstances.isEmpty()
                                                      ? QStringLiteral("new_copies_only")
                                                      : updateInstances))
                         + (replace ? QStringLiteral(", True") : QString()));
    }
    info(tr("Copy wizard finished: %1 item(s) into '%2'.").arg(items.size()).arg(destLibrary), false);
    return true;
}

void MainWindow::editSelectedCategory()
{
    const QString library = getCurrentLibraryName();
    const QString category = getCurrentCategoryName();
    if (library.isEmpty() || category.isEmpty()) {
        error(tr("Select a category first."), false);
        return;
    }
    const QString libPath = getLibraryPath(library);
    QStringList members = readLibraryCategories(libPath, category);
    QStringList libraryCells = discoverCellNamesFromDisk(library);
    if (libraryCells.isEmpty()) {
        libraryCells = getCurrentGroups(library);
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Edit Category %1").arg(category));
    auto *layout = new QVBoxLayout(&dialog);
    auto *lists = new QHBoxLayout();
    auto *available = new QListWidget(&dialog);
    auto *selected = new QListWidget(&dialog);
    available->setSelectionMode(QAbstractItemView::ExtendedSelection);
    selected->setSelectionMode(QAbstractItemView::ExtendedSelection);
    for (const QString &cell : libraryCells) {
        if (!members.contains(cell)) {
            available->addItem(cell);
        }
    }
    selected->addItems(members);
    lists->addWidget(available);
    auto *buttons = new QVBoxLayout();
    auto *addBtn = new QPushButton(tr("Add >"), &dialog);
    auto *removeBtn = new QPushButton(tr("< Remove"), &dialog);
    buttons->addStretch();
    buttons->addWidget(addBtn);
    buttons->addWidget(removeBtn);
    buttons->addStretch();
    lists->addLayout(buttons);
    lists->addWidget(selected);
    layout->addLayout(lists);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(box);
    connect(addBtn, &QPushButton::clicked, &dialog, [available, selected]() {
        const auto chosen = available->selectedItems();
        for (QListWidgetItem *item : chosen) {
            selected->addItem(item->text());
            delete available->takeItem(available->row(item));
        }
    });
    connect(removeBtn, &QPushButton::clicked, &dialog, [available, selected]() {
        const auto chosen = selected->selectedItems();
        for (QListWidgetItem *item : chosen) {
            available->addItem(item->text());
            delete selected->takeItem(selected->row(item));
        }
    });
    connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QStringList cells;
    for (int i = 0; i < selected->count(); ++i) {
        cells << selected->item(i)->text();
    }
    QString err;
    lmCategorySetCells(library, category, cells, &err);
}

void MainWindow::renameSelectedCategory()
{
    const QString library = getCurrentLibraryName();
    const QString category = getCurrentCategoryName();
    if (library.isEmpty() || category.isEmpty()) {
        return;
    }
    bool ok = false;
    const QString newName = QInputDialog::getText(this, tr("Rename Category"), tr("New name:"),
                                                  QLineEdit::Normal, category, &ok).trimmed();
    if (!ok || newName.isEmpty() || newName == category) {
        return;
    }
    QString err;
    lmCategoryRename(library, category, newName, &err);
}

void MainWindow::openSelectedCategoryFile()
{
    QTreeWidgetItem *item = m_ui->listCategories->currentItem();
    if (!item) {
        return;
    }
    const QString tool = m_properties->get<QString>("Editor");
    if (tool.isEmpty()) {
        error(tr("Please specify tool first."));
        return;
    }
    const QString libPath = getCurrentLibraryPath();
    if (!QFileInfo(libPath).exists()) {
        return;
    }
    const QString catFile = QDir::toNativeSeparators(QDir(libPath).filePath(item->text(0) + QStringLiteral(".group")));
    if (!QFileInfo(catFile).exists()) {
        return;
    }
    QProcess::startDetached(tool, QStringList() << catFile);
}

void MainWindow::showHierarchyWalkDialog()
{
    const QString library = getCurrentLibraryName();
    const QString cell = getCurrentGroupName();
    if (library.isEmpty() || cell.isEmpty()) {
        error(tr("Select a cell first."), false);
        return;
    }
    QString err;
    lmHierarchyWalk(library, cell, getCurrentViewName(), QStringList(), &err);
}

void MainWindow::showCopyWizardDialog()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Copy Wizard"));
    auto *form = new QFormLayout(&dialog);
    auto *mode = new QComboBox(&dialog);
    mode->addItems(QStringList() << QStringLiteral("simple") << QStringLiteral("hierarchical")
                                 << QStringLiteral("exact") << QStringLiteral("by_view"));
    auto *srcLib = new QLineEdit(getCurrentLibraryName(), &dialog);
    auto *destLib = new QLineEdit(&dialog);
    auto *cell = new QLineEdit(getCurrentGroupName(), &dialog);
    auto *view = new QLineEdit(getCurrentViewName(), &dialog);
    auto *newName = new QLineEdit(&dialog);
    auto *skip = new QLineEdit(&dialog);
    auto *cellFilter = new QLineEdit(&dialog);
    auto *viewFilter = new QLineEdit(&dialog);
    auto *update = new QComboBox(&dialog);
    update->addItems(QStringList() << QStringLiteral("new_copies_only") << QStringLiteral("entire_library"));
    form->addRow(tr("Mode"), mode);
    form->addRow(tr("Source library"), srcLib);
    form->addRow(tr("Destination library"), destLib);
    form->addRow(tr("Cell"), cell);
    form->addRow(tr("View"), view);
    form->addRow(tr("New name"), newName);
    form->addRow(tr("Skip libraries"), skip);
    form->addRow(tr("Cell filter"), cellFilter);
    form->addRow(tr("View filter"), viewFilter);
    form->addRow(tr("Update instances"), update);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString err;
    lmCopyWizard(mode->currentText(), srcLib->text().trimmed(), destLib->text().trimmed(),
                 cell->text().trimmed(), view->text().trimmed(), newName->text().trimmed(),
                 QStringList(), splitNames(skip->text()), cellFilter->text().trimmed(),
                 viewFilter->text().trimmed(), update->currentText(), false, &err);
}

void MainWindow::showChangeReferencesDialog()
{
    const QString library = getCurrentLibraryName();
    if (library.isEmpty()) {
        error(tr("Select a library first."), false);
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Change References"));
    auto *form = new QFormLayout(&dialog);
    auto *fromCell = new QLineEdit(getCurrentGroupName(), &dialog);
    auto *toCell = new QLineEdit(&dialog);
    form->addRow(tr("From cell"), fromCell);
    form->addRow(tr("To cell"), toCell);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString err;
    lmChangeReferences(library, fromCell->text().trimmed(), toCell->text().trimmed(), &err);
}
