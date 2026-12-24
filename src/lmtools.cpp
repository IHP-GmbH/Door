#include "mainwindow.h"
#include "libman_test_mode.h"
#include "property.h"
#include "sessionlog.h"
#include "ui_mainwindow.h"

#include "room/room_path_utils.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVector>
#include <QVBoxLayout>

#include <exception>

#ifndef LIBMAN_NO_ROOM
#include "database.h"
#include "instance.h"
#include "lib.h"
#include "room_json_io.h"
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

void fillNameCombo(QComboBox *box, const QStringList &names, const QString &current, bool editable)
{
    if (!box) {
        return;
    }
    const QString keep = current.trimmed();
    box->blockSignals(true);
    box->clear();
    box->setEditable(editable);
    box->addItems(names);
    if (!keep.isEmpty()) {
        const int index = box->findText(keep);
        if (index >= 0) {
            box->setCurrentIndex(index);
        } else if (editable) {
            box->setEditText(keep);
        } else if (box->count() > 0) {
            box->setCurrentIndex(0);
        }
    } else if (box->count() > 0 && !editable) {
        box->setCurrentIndex(0);
    }
    box->blockSignals(false);
}

QString comboText(const QComboBox *box)
{
    return box ? box->currentText().trimmed() : QString();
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
    QSet<QString> keptSet;
    QSet<QString> skippedSet;
    QSet<QString> nonWalkableSet;
    QSet<QString> unresolvedSet;
    QHash<QString, QString> treeLabels;
    QHash<QString, QStringList> treeChildren;
    QStringList printRoots;
#ifndef LIBMAN_NO_ROOM
    QHash<QString, QStringList> cellsByLibrary;
    QHash<QString, QString> masterLibraryCache;
    RoomCellReader::CoreHierarchy startHier;
    bool haveStartHier = false;
#endif

    auto treeKey = [](const QString &nodeLibrary, const QString &nodeCell, const QString &nodeView) {
        return nodeLibrary + QLatin1Char('\n') + nodeCell + QLatin1Char('\n') + nodeView;
    };
    auto rememberNode = [&](const QString &key, const QString &label) {
        if (!treeLabels.contains(key)) {
            treeLabels.insert(key, label);
        }
    };
#ifndef LIBMAN_NO_ROOM
    auto rememberChild = [&](const QString &parentKey, const QString &childKey, const QString &label) {
        rememberNode(childKey, label);
        QStringList &children = treeChildren[parentKey];
        if (!children.contains(childKey)) {
            children << childKey;
        }
    };
#endif

    auto mark = [](QStringList *out, QSet<QString> *seen, const QString &line) {
        if (!seen->contains(line)) {
            seen->insert(line);
            *out << line;
        }
    };
#ifndef LIBMAN_NO_ROOM
    auto libraryCells = [&](const QString &libraryName) -> QStringList {
        if (!cellsByLibrary.contains(libraryName)) {
            cellsByLibrary.insert(libraryName, discoverCellNamesFromDisk(libraryName));
        }
        return cellsByLibrary.value(libraryName);
    };
    auto resolveMaster = [&](const QString &fromLibrary, const QString &master) {
        const QString cacheKey = fromLibrary + QLatin1Char('\n') + master;
        if (masterLibraryCache.contains(cacheKey)) {
            return masterLibraryCache.value(cacheKey);
        }
        QString resolved;
        if (libraryCells(fromLibrary).contains(master)
            || QFileInfo(QDir(getLibraryPath(fromLibrary)).filePath(master)).isDir()) {
            resolved = fromLibrary;
        } else {
            resolved = lmResolveMasterLibrary(fromLibrary, master);
        }
        masterLibraryCache.insert(cacheKey, resolved);
        return resolved;
    };
    auto nextViewFor = [&](const QString &masterLib, const QString &master, const QString &currentView) {
        if (!lmRoomWalkPath(masterLib, master, currentView).isEmpty()) {
            return currentView;
        }
        if (!lmRoomWalkPath(masterLib, master, QStringLiteral("schematic")).isEmpty()) {
            return QStringLiteral("schematic");
        }
        if (!lmRoomWalkPath(masterLib, master, QStringLiteral("layout")).isEmpty()) {
            return QStringLiteral("layout");
        }
        if (!lmRoomWalkPath(masterLib, master, QStringLiteral("symbol")).isEmpty()) {
            return QStringLiteral("symbol");
        }
        return currentView;
    };
#endif

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QApplication::processEvents();
    while (!pending.isEmpty()) {
        const Node node = pending.takeFirst();
        const QString key = node.library + QLatin1Char('/') + node.cell + QLatin1Char('/') + node.view;
        if (visited.contains(key)) {
            continue;
        }
        visited.insert(key);

        const bool skipLib = skip.contains(node.library) && node.library != library;
        if (skipLib) {
            const QString skippedLabel = node.library + QLatin1Char('/') + node.cell
                + (pdkMembers.contains(node.library) ? QStringLiteral(" (PDK)") : QString());
            rememberNode(key, skippedLabel);
            mark(&skipped, &skippedSet, skippedLabel);
            continue;
        }

        const QString roomPath = lmRoomWalkPath(node.library, node.cell, node.view);
        if (roomPath.isEmpty()) {
            const QString native = getViewPath(node.library, node.cell, node.view);
            if (!native.isEmpty() && QFileInfo::exists(native)) {
                const QString nativeLabel = node.library + QLatin1Char('/') + node.cell + QLatin1Char('/') + node.view;
                rememberNode(key, node.cell);
                mark(&nonWalkable, &nonWalkableSet, nativeLabel);
                mark(&kept, &keptSet, nativeLabel);
            } else if (node.library == library && node.cell == cell) {
                QApplication::restoreOverrideCursor();
                return lmFail(errorOut, tr("No view '%1' for %2/%3.").arg(node.view, node.library, node.cell));
            }
            continue;
        }

        mark(&kept, &keptSet, node.library + QLatin1Char('/') + node.cell + QLatin1Char('/') + node.view);
        rememberNode(key, node.library == library ? node.cell
                                                  : node.library + QLatin1Char('/') + node.cell);

#ifdef LIBMAN_NO_ROOM
        Q_UNUSED(roomPath);
        if (printRoots.isEmpty()) {
            printRoots << key;
        }
#else
        RoomCellReader::CoreHierarchy hier;
        const QString cacheKey = QFileInfo(roomPath).absoluteFilePath();
        const auto cached = m_coreCache.constFind(cacheKey);
        if (cached != m_coreCache.cend() && cached.value() && cached.value()->loaded) {
            hier = cached.value()->hierarchy;
        } else {
            RoomCellReader reader(roomPath);
            if (!reader.readHierarchy(hier)) {
                QApplication::restoreOverrideCursor();
                const QString detail = reader.getErrors().join(QLatin1Char('\n'));
                return lmFail(errorOut, tr("Failed to walk %1: %2")
                                            .arg(roomPath, detail.isEmpty()
                                                               ? tr("hierarchy sniff failed")
                                                               : detail));
            }
            auto entry = ensureCoreLoaded(roomPath);
            entry->hierarchy = hier;
            entry->loaded = true;
            entry->errors = reader.getErrors();
        }
        if (!haveStartHier && node.library == library && node.cell == cell && node.view == startView) {
            startHier = hier;
            haveStartHier = true;
        }

        QStringList roots;
        if (hier.allCells.contains(node.cell)) {
            roots << node.cell;
        } else if (!hier.topCells.isEmpty()) {
            roots = hier.topCells;
        } else {
            roots = hier.allCells.values();
        }

        QMap<QString, QStringList> childrenByCell = hier.children;
        const qint64 roomBytes = QFileInfo(roomPath).size();
        if (childrenByCell.isEmpty() && roomBytes > 0 && roomBytes < 8 * 1024 * 1024
            && !room::RoomJsonIo::isJsonRoom(roomPath.toStdString())) {
            try {
                const room::Database db = room::Database::loadFromFile(roomPath.toStdString());
                QSet<QString> rootSet = QSet<QString>::fromList(roots);
                for (const room::Cell &designCell : db.lib().cells()) {
                    const QString designName = QString::fromStdString(designCell.name());
                    if (!rootSet.contains(designName)) {
                        continue;
                    }
                    QStringList masters;
                    for (const room::CellContent &content : designCell.contents()) {
                        for (const room::Instance &instance : content.block().instances()) {
                            const QString master = QString::fromStdString(instance.cellName()).trimmed();
                            if (!master.isEmpty() && !masters.contains(master)) {
                                masters << master;
                            }
                        }
                    }
                    childrenByCell.insert(designName, masters);
                    hier.allCells.insert(designName);
                }
            } catch (const std::exception &ex) {
                QApplication::restoreOverrideCursor();
                return lmFail(errorOut, tr("Failed to walk %1: %2")
                                            .arg(roomPath, QString::fromUtf8(ex.what())));
            }
        }

        QStringList filePending = roots;
        QSet<QString> fileVisited;
        while (!filePending.isEmpty()) {
            const QString fileCell = filePending.takeFirst();
            if (fileCell.isEmpty() || fileVisited.contains(fileCell)) {
                continue;
            }
            fileVisited.insert(fileCell);
            if (fileCell != node.cell) {
                mark(&kept, &keptSet, node.library + QLatin1Char('/') + fileCell + QLatin1Char('/') + node.view);
            }
            const QString fileKey = treeKey(node.library, fileCell, node.view);
            rememberNode(fileKey, node.library == library ? fileCell
                                                          : node.library + QLatin1Char('/') + fileCell);
            const QStringList children = childrenByCell.value(fileCell);
            for (const QString &master : children) {
                if (master.isEmpty()) {
                    continue;
                }
                if (hier.allCells.contains(master)) {
                    rememberChild(fileKey, treeKey(node.library, master, node.view),
                                  node.library == library ? master
                                                          : node.library + QLatin1Char('/') + master);
                    filePending.append(master);
                    continue;
                }
                const QString masterLib = resolveMaster(node.library, master);
                if (masterLib.isEmpty()) {
                    rememberChild(fileKey, QStringLiteral("?") + QLatin1Char('\n') + master, master);
                    mark(&unresolved, &unresolvedSet, master);
                    continue;
                }
                const QString masterView = nextViewFor(masterLib, master, node.view);
                const bool masterSkipped = skip.contains(masterLib) && masterLib != library;
                const QString masterLabel = masterLib + QLatin1Char('/') + master
                    + (masterSkipped && pdkMembers.contains(masterLib) ? QStringLiteral(" (PDK)") : QString());
                rememberChild(fileKey, treeKey(masterLib, master, masterView), masterLabel);
                pending.append({masterLib, master, masterView});
            }
        }
#endif
    }
    QApplication::restoreOverrideCursor();

    if (keptOut) {
        *keptOut = kept;
    }
    if (skippedOut) {
        *skippedOut = skipped;
    }

    info(tr("Hierarchy %1/%2/%3").arg(library, cell, startView), false);
#ifndef LIBMAN_NO_ROOM
    if (haveStartHier) {
        QStringList layoutRoots;
        if (startHier.allCells.contains(cell)) {
            layoutRoots << cell;
        } else {
            layoutRoots = startHier.topCells;
            if (layoutRoots.size() == 1) {
                const QStringList topChildren = startHier.children.value(layoutRoots.first());
                if (!topChildren.isEmpty()) {
                    layoutRoots = topChildren;
                }
            }
        }
        for (const QString &rootCell : layoutRoots) {
            const QString rootKey = treeKey(library, rootCell, startView);
            rememberNode(rootKey, rootCell);
            printRoots << rootKey;
        }
    }
#endif
    if (printRoots.isEmpty()) {
        const QString startKey = treeKey(library, cell, startView);
        rememberNode(startKey, cell);
        printRoots << startKey;
    }

    const int lineCap = 500000;
    struct TreeFrame {
        QString key;
        QString prefix;
        int nextChild = 0;
    };
    m_hierarchyTreeLines.clear();
    m_hierarchyTreeNext = 0;
    for (int rootIndex = 0; rootIndex < printRoots.size(); ++rootIndex) {
        if (m_hierarchyTreeLines.size() >= lineCap) {
            break;
        }
        const QString rootKey = printRoots.at(rootIndex);
        m_hierarchyTreeLines << treeLabels.value(rootKey, rootKey);
        QVector<TreeFrame> stack;
        stack.append({rootKey, QString(), 0});
        QSet<QString> path;
        path.insert(rootKey);
        while (!stack.isEmpty() && m_hierarchyTreeLines.size() < lineCap) {
            TreeFrame &frame = stack.last();
            const QStringList kids = treeChildren.value(frame.key);
            if (frame.nextChild >= kids.size()) {
                path.remove(frame.key);
                stack.removeLast();
                continue;
            }
            const int childIndex = frame.nextChild++;
            const QString childKey = kids.at(childIndex);
            const bool last = childIndex + 1 == kids.size();
            const QString branch = last ? QStringLiteral("\u2514\u2500\u2500 ")
                                        : QStringLiteral("\u251C\u2500\u2500 ");
            QString label = treeLabels.value(childKey, childKey);
            const bool cycle = path.contains(childKey);
            if (cycle) {
                label += QStringLiteral(" (cycle)");
            }
            m_hierarchyTreeLines << frame.prefix + branch + label;
            if ((m_hierarchyTreeLines.size() % 2000) == 0) {
                QApplication::processEvents();
            }
            if (cycle) {
                continue;
            }
            const QString childPrefix = frame.prefix + (last ? QStringLiteral("    ")
                                                             : QStringLiteral("\u2502   "));
            path.insert(childKey);
            stack.append({childKey, childPrefix, 0});
        }
    }
    printHierarchyTreePage();
    info(tr("Cells: %1").arg(kept.size()), false);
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
    dialog.resize(460, 360);
    auto *form = new QFormLayout(&dialog);
    auto *mode = new QComboBox(&dialog);
    mode->addItems(QStringList() << QStringLiteral("simple") << QStringLiteral("hierarchical")
                                 << QStringLiteral("exact") << QStringLiteral("by_view"));
    const QStringList libraries = registeredLibraryNames();
    auto *srcLib = new QComboBox(&dialog);
    auto *destLib = new QComboBox(&dialog);
    auto *cell = new QComboBox(&dialog);
    auto *view = new QComboBox(&dialog);
    auto *newName = new QLineEdit(&dialog);
    auto *skip = new QComboBox(&dialog);
    auto *cellFilter = new QComboBox(&dialog);
    auto *viewFilter = new QComboBox(&dialog);
    auto *update = new QComboBox(&dialog);
    update->addItems(QStringList() << QStringLiteral("new_copies_only") << QStringLiteral("entire_library"));
    fillNameCombo(srcLib, libraries, getCurrentLibraryName(), false);
    fillNameCombo(destLib, libraries, QString(), true);
    destLib->setCurrentIndex(-1);
    destLib->setEditText(QString());
    fillNameCombo(skip, QStringList() << QString() << libraries, QString(), true);

    auto cellsForLibrary = [this](const QString &library) {
        QStringList cells = discoverCellNamesFromDisk(library);
        if (cells.isEmpty()) {
            cells = getCurrentGroups(library);
        }
        return cells;
    };
    auto viewsForCell = [this](const QString &library, const QString &cellName) {
        QStringList views;
        views << QString();
        views << discoverViewNamesFromDisk(library, cellName);
        return views;
    };
    auto refreshCopyFilters = [&]() {
        const QString library = comboText(srcLib);
        const QStringList cells = cellsForLibrary(library);
        fillNameCombo(cellFilter, QStringList() << QString() << cells, comboText(cellFilter), true);
        QStringList views;
        views << QString();
        for (const QString &cellName : cells) {
            for (const QString &viewName : discoverViewNamesFromDisk(library, cellName)) {
                if (!views.contains(viewName)) {
                    views << viewName;
                }
            }
        }
        fillNameCombo(viewFilter, views, comboText(viewFilter), true);
    };
    auto refreshViews = [&]() {
        const QString keepView = comboText(view);
        fillNameCombo(view, viewsForCell(comboText(srcLib), comboText(cell)),
                      keepView.isEmpty() ? getCurrentViewName() : keepView, false);
        refreshCopyFilters();
    };
    auto refreshCells = [&]() {
        const QString keepCell = comboText(cell);
        fillNameCombo(cell, cellsForLibrary(comboText(srcLib)),
                      keepCell.isEmpty() ? getCurrentGroupName() : keepCell, false);
        refreshViews();
    };
    refreshCells();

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
    connect(srcLib, &QComboBox::currentTextChanged, &dialog, refreshCells);
    connect(cell, &QComboBox::currentTextChanged, &dialog, refreshViews);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString err;
    lmCopyWizard(mode->currentText(), comboText(srcLib), comboText(destLib),
                 comboText(cell), comboText(view), newName->text().trimmed(),
                 QStringList(), splitNames(comboText(skip)), comboText(cellFilter),
                 comboText(viewFilter), update->currentText(), false, &err);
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
    QStringList cells = discoverCellNamesFromDisk(library);
    if (cells.isEmpty()) {
        cells = getCurrentGroups(library);
    }
    auto *fromCell = new QComboBox(&dialog);
    auto *toCell = new QComboBox(&dialog);
    fillNameCombo(fromCell, cells, getCurrentGroupName(), false);
    fillNameCombo(toCell, QStringList() << QString() << cells, QString(), false);
    toCell->setCurrentIndex(0);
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
    lmChangeReferences(library, comboText(fromCell), comboText(toCell), &err);
}

bool MainWindow::nameMatchesListFilter(const QString &name, const QString &filter) const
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

void MainWindow::applyUserLibraryGroups()
{
    if (m_userLibraryGroups.isEmpty()) {
        return;
    }
    QMap<QString, QStringList> combined;
    for (const QPair<QString, QStringList> &group : m_userLibraryGroups) {
        combined.insert(group.first, group.second);
    }
    loadCombinedLibs(combined);
    for (int i = 0; i < m_ui->treeLibs->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_ui->treeLibs->topLevelItem(i);
        if (!item || item->childCount() == 0) {
            continue;
        }
        if (item->data(0, RoleType).toInt() == ItemPdkRoot) {
            continue;
        }
        if (combined.contains(item->text(0))) {
            item->setData(0, RoleType, ItemUserGroup);
            item->setExpanded(true);
        }
    }
}

void MainWindow::populateCombinedLibraryGroup(const QString &groupName)
{
    QTreeWidgetItem *groupItem = getTreeItemByName(groupName);
    if (!groupItem || groupItem->childCount() == 0) {
        clearLibrarySelectionDependentViews();
        return;
    }

    m_ui->listGroups->clear();
    m_ui->listViews->clear();
    m_ui->listCategories->clear();
    m_ui->listDocumentation->clear();
    if (m_ui->listFiles) {
        m_ui->listFiles->clear();
    }

    QMap<QString, int> cellCounts;
    QMap<QString, int> categoryCounts;
    QVector<QPair<QString, QString>> cells;
    QVector<QPair<QString, QString>> categories;
    for (int i = 0; i < groupItem->childCount(); ++i) {
        QTreeWidgetItem *child = groupItem->child(i);
        if (!child) {
            continue;
        }
        const QString libName = child->text(0);
        const QStringList libCells = getCurrentGroups(libName);
        for (const QString &cell : libCells) {
            cells.append(qMakePair(libName, cell));
            cellCounts[cell] = cellCounts.value(cell) + 1;
        }
        const QString libPath = getLibraryPath(libName);
        QDir catDir(libPath);
        const QStringList catFiles = catDir.entryList(QStringList() << QStringLiteral("*.group"), QDir::Files);
        for (const QString &catFile : catFiles) {
            const QString catName = QFileInfo(catFile).completeBaseName();
            categories.append(qMakePair(libName, catName));
            categoryCounts[catName] = categoryCounts.value(catName) + 1;
        }
    }

    m_ui->listDocumentation->clear();
    if (!libmanAutomatedTestRun()) {
        for (int i = 0; i < groupItem->childCount(); ++i) {
            QTreeWidgetItem *child = groupItem->child(i);
            if (!child) {
                continue;
            }
            const QStringList docs = findLibraryDocuments(getLibraryPath(child->text(0)));
            for (const QString &absPath : docs) {
                QTreeWidgetItem *docItem = new QTreeWidgetItem;
                docItem->setText(0, QFileInfo(absPath).fileName()
                                         + QStringLiteral(" (") + child->text(0) + QLatin1Char(')'));
                docItem->setToolTip(0, absPath);
                docItem->setData(0, RoleDocumentPath, absPath);
                m_ui->listDocumentation->addTopLevelItem(docItem);
            }
        }
    }

    for (const QPair<QString, QString> &entry : cells) {
        QListWidgetItem *item = new QListWidgetItem;
        const QString display = cellCounts.value(entry.second) > 1
            ? entry.second + QStringLiteral(" (") + entry.first + QLatin1Char(')')
            : entry.second;
        item->setText(display);
        item->setData(Qt::UserRole, entry.second);
        item->setData(Qt::UserRole + 1, entry.first);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        m_ui->listGroups->addItem(item);
    }
    m_ui->listGroups->sortItems();

    for (const QPair<QString, QString> &entry : categories) {
        QTreeWidgetItem *item = new QTreeWidgetItem;
        const QString display = categoryCounts.value(entry.second) > 1
            ? entry.second + QStringLiteral(" (") + entry.first + QLatin1Char(')')
            : entry.second;
        item->setText(0, display);
        item->setData(0, RoleCellName, entry.second);
        item->setData(0, RoleLibraryName, entry.first);
        m_ui->listCategories->addTopLevelItem(item);
    }
    m_ui->listCategories->sortByColumn(0, Qt::AscendingOrder);
    refreshShowFiles();
    updateLibraryActionStates();
}

QStringList MainWindow::listNonViewFiles(const QString &library, const QString &cell) const
{
    QStringList files;
    const QString libPath = getLibraryPath(library);
    if (libPath.isEmpty() || !QFileInfo(libPath).isDir()) {
        return files;
    }

    QSet<QString> viewPaths;
    const QStringList cells = cell.trimmed().isEmpty()
        ? discoverCellNamesFromDisk(library)
        : QStringList() << cell.trimmed();
    auto addViews = [&](const QString &cellName) {
        const QStringList views = discoverViewNamesFromDisk(library, cellName);
        for (const QString &view : views) {
            const QString path = getViewPath(library, cellName, view);
            if (!path.isEmpty()) {
                viewPaths.insert(QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath()).toLower());
            }
        }
    };
    if (cell.trimmed().isEmpty()) {
        for (const QString &cellName : cells) {
            addViews(cellName);
        }
    } else {
        addViews(cell.trimmed());
    }

    QStringList supported = collectSupportedViewSuffixes();
    for (QString &view : supported) {
        view = view.trimmed().toLower();
    }
    supported.removeAll(QString());

    auto considerDir = [&](const QString &dirPath) {
        QDir dir(dirPath);
        const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : entries) {
            const QString suffix = fi.suffix().toLower();
            if (suffix == QLatin1String("group")
                || suffix == QLatin1String("pdf")
                || suffix == QLatin1String("htm")
                || suffix == QLatin1String("html")
                || suffix == QLatin1String("md")) {
                continue;
            }
            const QString abs = QDir::fromNativeSeparators(fi.absoluteFilePath());
            if (viewPaths.contains(abs.toLower())) {
                continue;
            }
            QString viewName;
            QString cellName;
            if (resolveCellViewFromPath(fi.absoluteFilePath(), &cellName, &viewName)
                && supported.contains(viewName.trimmed().toLower())) {
                continue;
            }
            files << QDir::toNativeSeparators(fi.absoluteFilePath());
        }
    };

    if (cell.trimmed().isEmpty()) {
        considerDir(libPath);
    } else {
        const QString cellDir = QDir(libPath).filePath(cell.trimmed());
        if (QFileInfo(cellDir).isDir()) {
            considerDir(cellDir);
        } else {
            considerDir(libPath);
        }
    }
    files.sort(Qt::CaseInsensitive);
    return files;
}

void MainWindow::refreshShowFiles()
{
    if (!m_ui || !m_ui->listFiles) {
        return;
    }
    m_ui->listFiles->clear();
    const QString library = getCurrentLibraryName();
    if (library.isEmpty()) {
        return;
    }
    const QStringList files = listNonViewFiles(library, getCurrentGroupName());
    for (const QString &path : files) {
        QListWidgetItem *item = new QListWidgetItem(QFileInfo(path).fileName());
        item->setData(Qt::UserRole, path);
        item->setToolTip(path);
        m_ui->listFiles->addItem(item);
    }
}

void MainWindow::showFilesMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_ui->listFiles->itemAt(pos);
    if (!item) {
        return;
    }
    m_ui->listFiles->setCurrentItem(item);
    const QString path = item->data(Qt::UserRole).toString();
    QMenu menu(this);
    QAction *infoAct = menu.addAction(tr("Info"));
    QAction *copyAct = menu.addAction(tr("Copy"));
    QAction *renameAct = menu.addAction(tr("Rename"));
    QAction *deleteAct = menu.addAction(tr("Delete"));
    QAction *chosen = menu.exec(m_ui->listFiles->mapToGlobal(pos));
    if (!chosen) {
        return;
    }
    const QString library = getCurrentLibraryName();
    if (chosen != infoAct && refuseIfPdkLibraryLocked(library)) {
        return;
    }
    if (chosen == infoAct) {
        const QFileInfo fi(path);
        info(tr("File '%1'\nPath: %2\nSize: %3 bytes")
                 .arg(fi.fileName(), QDir::toNativeSeparators(path))
                 .arg(fi.size()),
             false);
        return;
    }
    if (chosen == copyAct) {
        const QString dest = generateCopyName(QFileInfo(path).completeBaseName(),
                                              QFileInfo(path).absolutePath(),
                                              QFileInfo(path).suffix().isEmpty()
                                                  ? QString()
                                                  : QLatin1Char('.') + QFileInfo(path).suffix());
        if (!QFile::copy(path, dest)) {
            error(tr("Failed to copy:\n%1").arg(path), false);
            return;
        }
        info(tr("Copied file to '%1'.").arg(QDir::toNativeSeparators(dest)), false);
        refreshShowFiles();
        return;
    }
    if (chosen == renameAct) {
        bool ok = false;
        const QString newName = QInputDialog::getText(this, tr("Rename File"), tr("New name:"),
                                                      QLineEdit::Normal, QFileInfo(path).fileName(), &ok).trimmed();
        if (!ok || newName.isEmpty() || newName == QFileInfo(path).fileName()) {
            return;
        }
        const QString dest = QDir(QFileInfo(path).absolutePath()).filePath(newName);
        if (QFileInfo::exists(dest) || !QFile::rename(path, dest)) {
            error(tr("Failed to rename:\n%1").arg(path), false);
            return;
        }
        refreshShowFiles();
        return;
    }
    if (chosen == deleteAct) {
        if (QMessageBox::question(this, tr("Delete File"),
                                  tr("Delete '%1'?").arg(QFileInfo(path).fileName()))
            != QMessageBox::Yes) {
            return;
        }
        if (!QFile::remove(path)) {
            error(tr("Failed to delete:\n%1").arg(path), false);
            return;
        }
        refreshShowFiles();
    }
}

bool MainWindow::lmDeleteByView(const QString &library,
                                const QString &cellFilter,
                                const QString &viewFilter,
                                bool deleteFiles,
                                QString *errorOut)
{
    if (library.isEmpty()) {
        return lmFail(errorOut, tr("delete_by_view() needs a library."));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }

    QStringList matches;
    const QStringList cells = discoverCellNamesFromDisk(library);
    for (const QString &cell : cells) {
        if (!nameMatchesListFilter(cell, cellFilter)) {
            continue;
        }
        const QStringList views = discoverViewNamesFromDisk(library, cell);
        for (const QString &view : views) {
            if (!nameMatchesListFilter(view, viewFilter)) {
                continue;
            }
            matches << cell + QLatin1Char('/') + view;
        }
    }
    if (matches.isEmpty()) {
        return lmFail(errorOut, tr("delete_by_view() found no matching views."));
    }

    const bool wasConsole = m_lmCommandFromConsole;
    m_lmCommandFromConsole = true;
    for (const QString &line : matches) {
        const QStringList parts = line.split(QLatin1Char('/'));
        if (parts.size() < 2) {
            continue;
        }
        if (!lmDeleteView(library, parts.at(0), parts.at(1), deleteFiles, errorOut)) {
            m_lmCommandFromConsole = wasConsole;
            return false;
        }
    }
    m_lmCommandFromConsole = wasConsole;
    if (getCurrentLibraryName() == library) {
        loadGroups(library);
    }
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("delete_by_view(%1, %2, %3)")
                         .arg(SessionLog::pyQuote(library),
                              SessionLog::pyQuote(cellFilter),
                              SessionLog::pyQuote(viewFilter)));
    }
    info(tr("Deleted %1 view(s) in '%2'.").arg(matches.size()).arg(library), false);
    return true;
}

void MainWindow::showDeleteByViewDialog()
{
    const QString library = getCurrentLibraryName();
    if (library.isEmpty()) {
        error(tr("Select a library first."), false);
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Delete By View"));
    auto *form = new QFormLayout(&dialog);
    const QStringList cells = discoverCellNamesFromDisk(library);
    QStringList views;
    views << QString();
    for (const QString &cell : cells) {
        for (const QString &view : discoverViewNamesFromDisk(library, cell)) {
            if (!views.contains(view)) {
                views << view;
            }
        }
    }
    auto *cellFilter = new QComboBox(&dialog);
    auto *viewFilter = new QComboBox(&dialog);
    fillNameCombo(cellFilter, QStringList() << QString() << cells, QString(), true);
    fillNameCombo(viewFilter, views, QString(), true);
    auto *preview = new QListWidget(&dialog);
    form->addRow(tr("Cell filter"), cellFilter);
    form->addRow(tr("View filter"), viewFilter);
    form->addRow(tr("Preview"), preview);
    auto refreshPreview = [&]() {
        preview->clear();
        for (const QString &cell : cells) {
            if (!nameMatchesListFilter(cell, comboText(cellFilter))) {
                continue;
            }
            const QStringList cellViews = discoverViewNamesFromDisk(library, cell);
            for (const QString &view : cellViews) {
                if (!nameMatchesListFilter(view, comboText(viewFilter))) {
                    continue;
                }
                preview->addItem(cell + QLatin1Char('/') + view);
            }
        }
    };
    connect(cellFilter, &QComboBox::currentTextChanged, &dialog, refreshPreview);
    connect(viewFilter, &QComboBox::currentTextChanged, &dialog, refreshPreview);
    refreshPreview();
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString err;
    lmDeleteByView(library, comboText(cellFilter), comboText(viewFilter), true, &err);
}
