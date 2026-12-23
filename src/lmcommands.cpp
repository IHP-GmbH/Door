#include "mainwindow.h"
#include "property.h"
#include "python_console.h"
#include "sessionlog.h"
#include "ui_mainwindow.h"

#include "room/room_path_utils.h"

#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QListWidget>
#include <QListWidgetItem>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVector>

#include <exception>

#ifndef LIBMAN_NO_ROOM
#include "database.h"
#include "instance.h"
#include "lib.h"
#endif

bool MainWindow::lmFail(QString *errorOut, const QString &message)
{
    if (errorOut) {
        *errorOut = message;
    }
    error(message, false);
    return false;
}

namespace {

QString jsonText(const QJsonObject &cmd, const char *key)
{
    return cmd.value(QLatin1String(key)).toString().trimmed();
}

bool validLmName(const QString &name)
{
    return !name.isEmpty()
        && name != QLatin1String(".")
        && name != QLatin1String("..")
        && !name.contains(QLatin1Char('/'))
        && !name.contains(QLatin1Char('\\'));
}

QString rewriteStoredCellPath(const QString &storedPath,
                              const QString &libRoot,
                              const QString &oldCell,
                              const QString &newCell)
{
    if (storedPath.isEmpty() || libRoot.isEmpty() || oldCell.isEmpty() || newCell.isEmpty()) {
        return storedPath;
    }

    const QString pathFwd = QDir::cleanPath(QDir::fromNativeSeparators(storedPath));
    const QString rootFwd = QDir::cleanPath(QDir::fromNativeSeparators(libRoot));
    const QString oldDir = rootFwd + QLatin1Char('/') + oldCell;
    if (pathFwd.compare(oldDir, Qt::CaseInsensitive) == 0) {
        return QDir::toNativeSeparators(rootFwd + QLatin1Char('/') + newCell);
    }
    if (pathFwd.startsWith(oldDir + QLatin1Char('/'), Qt::CaseInsensitive)) {
        return QDir::toNativeSeparators(rootFwd + QLatin1Char('/') + newCell
                                        + pathFwd.mid(oldDir.size()));
    }

    const QFileInfo fi(pathFwd);
    const QString parent = QDir::cleanPath(fi.absolutePath());
    const QString fileName = fi.fileName();
    const bool inCellDir = parent.compare(oldDir, Qt::CaseInsensitive) == 0;
    const bool atLibRoot = parent.compare(rootFwd, Qt::CaseInsensitive) == 0;
    if ((inCellDir || atLibRoot)
        && fileName.startsWith(oldCell + QLatin1Char('.'), Qt::CaseInsensitive)) {
        const QString renamed = newCell + fileName.mid(oldCell.size());
        const QString destParent = inCellDir ? (rootFwd + QLatin1Char('/') + newCell) : rootFwd;
        return QDir::toNativeSeparators(destParent + QLatin1Char('/') + renamed);
    }
    return storedPath;
}

bool renamePrefixedEntries(const QString &dirPath,
                           const QString &oldCell,
                           const QString &newCell,
                           QString *errorOut)
{
    QDir dir(dirPath);
    if (!dir.exists()) {
        return true;
    }
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        const QString name = entry.fileName();
        if (!name.startsWith(oldCell + QLatin1Char('.'), Qt::CaseInsensitive)) {
            continue;
        }
        const QString destName = newCell + name.mid(oldCell.size());
        const QString destPath = dir.filePath(destName);
        if (QFileInfo::exists(destPath)) {
            if (errorOut) {
                *errorOut = QObject::tr("Target already exists:\n%1").arg(destPath);
            }
            return false;
        }
        const bool renamed = entry.isDir() ? QDir().rename(entry.absoluteFilePath(), destPath)
                                           : QFile::rename(entry.absoluteFilePath(), destPath);
        if (!renamed) {
            if (errorOut) {
                *errorOut = QObject::tr("Failed to rename:\n%1\nto\n%2")
                                .arg(entry.absoluteFilePath(), destPath);
            }
            return false;
        }
    }
    return true;
}

bool jsonFlag(const QJsonObject &cmd, const char *key, bool fallback)
{
    if (!cmd.contains(QLatin1String(key))) {
        return fallback;
    }
    const QJsonValue value = cmd.value(QLatin1String(key));
    if (value.isBool()) {
        return value.toBool();
    }
    const QString text = value.toString().trimmed().toLower();
    if (text == QLatin1String("0") || text == QLatin1String("false") || text == QLatin1String("no")) {
        return false;
    }
    if (text == QLatin1String("1") || text == QLatin1String("true") || text == QLatin1String("yes")) {
        return true;
    }
    return fallback;
}

} // namespace

bool MainWindow::executeLmCommand(const QJsonObject &cmd, QString *errorOut)
{
    const QString op = jsonText(cmd, "cmd").toLower();
    const QString library = jsonText(cmd, "library");
    const QString cell = jsonText(cmd, "cell");
    const QString view = jsonText(cmd, "view");
    const QString path = jsonText(cmd, "path");
    const QString newName = jsonText(cmd, "new_name");

    m_lmCommandFromConsole = true;
    bool ok = false;
    if (op == QLatin1String("select")) {
        ok = lmSelect(library, cell, view, errorOut);
    } else if (op == QLatin1String("copy_library")) {
        ok = lmCopyLibrary(library, errorOut);
    } else if (op == QLatin1String("copy_cell")) {
        ok = lmCopyCell(library, cell, errorOut);
    } else if (op == QLatin1String("copy_view")) {
        ok = lmCopyView(library, cell, view, errorOut);
    } else if (op == QLatin1String("paste_library")) {
        ok = lmPasteLibrary(library, newName, errorOut);
    } else if (op == QLatin1String("paste_cell")) {
        ok = lmPasteCell(cell.isEmpty() ? library : cell, jsonText(cmd, "dest_library"),
                         jsonFlag(cmd, "replace", false), errorOut);
    } else if (op == QLatin1String("paste_view")) {
        ok = lmPasteView(library, cell, jsonFlag(cmd, "replace", false), errorOut);
    } else if (op == QLatin1String("delete_library")) {
        ok = lmDeleteLibrary(library, jsonFlag(cmd, "delete_files", true), errorOut);
    } else if (op == QLatin1String("delete_cell")) {
        ok = lmDeleteCell(library, cell, jsonFlag(cmd, "delete_files", true), errorOut);
    } else if (op == QLatin1String("delete_view")) {
        ok = lmDeleteView(library, cell, view, jsonFlag(cmd, "delete_files", true), errorOut);
    } else if (op == QLatin1String("rename_library")) {
        ok = lmRenameLibrary(library, newName, errorOut);
    } else if (op == QLatin1String("rename_cell")) {
        ok = lmRenameCell(library, cell, newName, jsonFlag(cmd, "update_instances", true), errorOut);
    } else if (op == QLatin1String("rename_view")) {
        ok = lmRenameView(library, cell, view, newName, errorOut);
    } else if (op == QLatin1String("create_library")) {
        ok = lmCreateLibrary(library, path, errorOut);
    } else if (op == QLatin1String("create_cell")) {
        ok = lmCreateCell(library, cell, errorOut);
    } else if (op == QLatin1String("create_view")) {
        ok = lmCreateView(library, cell, view, errorOut);
    } else if (op == QLatin1String("category_create")) {
        const QString name = jsonText(cmd, "name").isEmpty() ? jsonText(cmd, "category") : jsonText(cmd, "name");
        ok = lmCategoryCreate(library, name, errorOut);
    } else if (op == QLatin1String("category_set_cells")) {
        ok = lmCategorySetCells(library, jsonText(cmd, "category"), lmJsonStringList(cmd, "cells"), errorOut);
    } else if (op == QLatin1String("category_rename")) {
        ok = lmCategoryRename(library, jsonText(cmd, "category"), newName, errorOut);
    } else if (op == QLatin1String("category_delete")) {
        ok = lmCategoryDelete(library, jsonText(cmd, "category"), jsonFlag(cmd, "delete_files", true), errorOut);
    } else if (op == QLatin1String("hierarchy_walk")) {
        ok = lmHierarchyWalk(library, cell, view, lmJsonStringList(cmd, "skip_libraries"), errorOut);
    } else if (op == QLatin1String("copy_wizard")) {
        QString update = jsonText(cmd, "update_instances");
        if (update.isEmpty()) {
            update = QStringLiteral("new_copies_only");
        }
        ok = lmCopyWizard(jsonText(cmd, "mode"),
                          library,
                          jsonText(cmd, "dest_library"),
                          cell,
                          view,
                          newName,
                          lmJsonStringList(cmd, "views"),
                          lmJsonStringList(cmd, "skip_libraries"),
                          jsonText(cmd, "cell_filter"),
                          jsonText(cmd, "view_filter"),
                          update,
                          jsonFlag(cmd, "replace", false),
                          errorOut);
    } else if (op == QLatin1String("change_references")) {
        ok = lmChangeReferences(library, jsonText(cmd, "from_cell"), jsonText(cmd, "to_cell"), errorOut);
    } else if (op == QLatin1String("delete_by_view")) {
        ok = lmDeleteByView(library,
                            jsonText(cmd, "cell_filter"),
                            jsonText(cmd, "view_filter"),
                            jsonFlag(cmd, "delete_files", true),
                            errorOut);
    } else {
        ok = lmFail(errorOut, tr("Unknown Library Manager command '%1'.").arg(op));
    }
    m_lmCommandFromConsole = false;
    return ok;
}

bool MainWindow::lmSelect(const QString &library,
                          const QString &cell,
                          const QString &view,
                          QString *errorOut)
{
    if (library.isEmpty()) {
        return lmFail(errorOut, tr("select() needs a library name."));
    }
    QTreeWidgetItem *libItem = getTreeItemByName(library);
    if (!libItem) {
        return lmFail(errorOut, tr("Library '%1' is not in the open project.").arg(library));
    }

    m_ui->treeLibs->setCurrentItem(libItem);
    populateLibraryBrowser(library);

    if (!cell.isEmpty()) {
        QList<QListWidgetItem *> cells = m_ui->listGroups->findItems(cell, Qt::MatchExactly);
        if (cells.isEmpty()) {
            QString cellDir = resolveCellDirectory(library, cell);
            if (cellDir.isEmpty() || !QFileInfo(cellDir).isDir()) {
                const QString libRoot = getLibraryPath(library);
                if (!libRoot.isEmpty()) {
                    cellDir = QDir::toNativeSeparators(QDir(libRoot).filePath(cell));
                }
            }
            if (!QFileInfo(cellDir).isDir()) {
                return lmFail(errorOut, tr("Cell '%1' is not in library '%2'.").arg(cell, library));
            }
            m_ui->listGroups->addItem(cell);
            m_ui->listGroups->sortItems();
            cells = m_ui->listGroups->findItems(cell, Qt::MatchExactly);
        }
        m_ui->listGroups->setCurrentItem(cells.first());
        loadViews(library, cell);
    }

    if (!view.isEmpty()) {
        if (cell.isEmpty()) {
            return lmFail(errorOut, tr("select() needs a cell when a view is given."));
        }
        QTreeWidgetItem *viewItem = nullptr;
        for (int i = 0; i < m_ui->listViews->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = m_ui->listViews->topLevelItem(i);
            if (item && item->text(0) == view) {
                viewItem = item;
                break;
            }
        }
        if (!viewItem) {
            return lmFail(errorOut,
                          tr("View '%1' is not in '%2/%3'.").arg(view, library, cell));
        }
        m_ui->listViews->setCurrentItem(viewItem);
    }
    return true;
}

bool MainWindow::lmCopyLibrary(const QString &library, QString *errorOut)
{
    if (library.isEmpty()) {
        return lmFail(errorOut, tr("copy_library() needs a library name."));
    }
    const QString libPath = getLibraryPath(library);
    if (libPath.isEmpty() || !QFileInfo(libPath).exists()) {
        return lmFail(errorOut, tr("Library path does not exist for '%1'.").arg(library));
    }
    if (m_currentCopyState != PROJECT) {
        clearCurrentCopyState();
        m_currentCopyState = PROJECT;
    }
    if (!m_copyData.contains(library)) {
        addProjectToBeCopied(library);
    }
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("copy_library(%1)").arg(SessionLog::pyQuote(library)));
    }
    return true;
}

bool MainWindow::lmCopyCell(const QString &library, const QString &cell, QString *errorOut)
{
    if (library.isEmpty() || cell.isEmpty()) {
        return lmFail(errorOut, tr("copy_cell() needs a library and a cell."));
    }
    QString cellDir = resolveCellDirectory(library, cell);
    if (cellDir.isEmpty() || !QFileInfo(cellDir).isDir()) {
        const QString libRoot = getLibraryPath(library);
        if (!libRoot.isEmpty()) {
            cellDir = QDir::toNativeSeparators(QDir(libRoot).filePath(cell));
        }
    }
    if (!QFileInfo(cellDir).isDir()) {
        return lmFail(errorOut, tr("Cell folder not found for '%1'.").arg(cell));
    }

    m_copyData.clear();
    addGroupToBeCopied(cell, cellDir);
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("copy_cell(%1, %2)")
                         .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(cell)));
    }
    return true;
}

bool MainWindow::lmCopyView(const QString &library,
                            const QString &cell,
                            const QString &view,
                            QString *errorOut)
{
    if (library.isEmpty() || cell.isEmpty() || view.isEmpty()) {
        return lmFail(errorOut, tr("copy_view() needs a library, cell, and view."));
    }
    const QString viewPath = getViewPath(library, cell, view);
    if (!QFileInfo(viewPath).exists()) {
        return lmFail(errorOut, tr("View file does not exist for '%1/%2/%3'.")
                                          .arg(library, cell, view));
    }
    m_copyData.clear();
    addViewToBeCopied(viewPath);
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("copy_view(%1, %2, %3)")
                         .arg(SessionLog::pyQuote(library),
                              SessionLog::pyQuote(cell),
                              SessionLog::pyQuote(view)));
    }
    return true;
}

bool MainWindow::lmPasteLibrary(const QString &library, const QString &newName, QString *errorOut)
{
    if (library.isEmpty()) {
        return lmFail(errorOut, tr("paste_library() needs a source library."));
    }
    const QString srcPath = getLibraryPath(library);
    if (srcPath.isEmpty() || !QFileInfo(srcPath).isDir()) {
        return lmFail(errorOut, tr("Library path does not exist for '%1'.").arg(library));
    }

    QString destName = newName.trimmed();
    if (destName.isEmpty()) {
        destName = QFileInfo(generateCopyName(library, QFileInfo(srcPath).absolutePath())).completeBaseName();
    }
    if (getTreeItemByName(destName)) {
        return lmFail(errorOut, tr("Library '%1' already exists.").arg(destName));
    }

    const QString destPath = QDir::toNativeSeparators(QDir(QFileInfo(srcPath).absolutePath()).filePath(destName));
    if (QFileInfo::exists(destPath)) {
        return lmFail(errorOut, tr("Destination already exists:\n%1").arg(destPath));
    }

    copyDir(srcPath, destPath);
    if (!QFileInfo(destPath).isDir()) {
        return lmFail(errorOut, tr("Failed to paste library into:\n%1").arg(destPath));
    }

    QTreeWidgetItem *item = new QTreeWidgetItem;
    item->setText(0, destName);
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    m_ui->treeLibs->addTopLevelItem(item);
    m_properties->set(getLibraryKeyPrefix() + destName, destPath);
    setStateChanged();
    if (!m_currentProjFile.isEmpty()) {
        saveProjectFile(m_currentProjFile);
    }

    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("paste_library(%1, %2)")
                         .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(destName)));
    }
    info(tr("Copied '%1' to '%2'.").arg(library, destName), false);
    return true;
}

bool MainWindow::lmPasteCell(const QString &cell,
                             const QString &library,
                             bool replace,
                             QString *errorOut)
{
    if (!isGroupCopied() || m_copyData.count() != 2) {
        return lmFail(errorOut, tr("Copy buffer does not contain a cell."));
    }
    const QString groupName = cell.isEmpty() ? m_copyData.at(0) : cell;
    const QString srcCellDir = m_copyData.at(1);
    if (!QFileInfo(srcCellDir).isDir()) {
        return lmFail(errorOut, tr("Copied cell folder no longer exists:\n%1").arg(srcCellDir));
    }

    QString tarLibName = library.trimmed();
    if (tarLibName.isEmpty()) {
        tarLibName = getCurrentLibraryName();
    }
    if (refuseIfPdkLibraryLocked(tarLibName)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(tarLibName);
        }
        return false;
    }
    const QString tarLibPath = getLibraryPath(tarLibName);
    if (tarLibName.isEmpty() || !QFileInfo(tarLibPath).isDir()) {
        return lmFail(errorOut, tr("Select a directory library as the paste target."));
    }

    const QString destCellDir = QDir::toNativeSeparators(QDir(tarLibPath).filePath(groupName));
    if (emSetupPathsOverlap(srcCellDir, destCellDir)) {
        return lmFail(errorOut,
                      tr("Source and destination cell folders overlap. Nothing was changed:\n%1")
                          .arg(destCellDir));
    }
    if (QDir(destCellDir).exists()) {
        if (!replace) {
            return lmFail(errorOut, tr("Cell folder already exists:\n%1").arg(destCellDir));
        }
        QString copyErr;
        if (!replaceDirFromCopy(srcCellDir, destCellDir, &copyErr)) {
            return lmFail(errorOut, copyErr.isEmpty()
                                              ? tr("Failed to paste cell into:\n%1").arg(destCellDir)
                                              : copyErr);
        }
    } else {
        copyDir(srcCellDir, destCellDir);
        if (!QDir(destCellDir).exists()) {
            return lmFail(errorOut, tr("Failed to paste cell into:\n%1").arg(destCellDir));
        }
    }

    loadGroups(tarLibName);
    QList<QListWidgetItem *> items = m_ui->listGroups->findItems(groupName, Qt::MatchExactly);
    if (!items.isEmpty()) {
        m_ui->listGroups->setCurrentItem(items.first());
        loadViews(tarLibName, groupName);
    }
    setStateChanged();
    if (!m_currentProjFile.isEmpty()) {
        saveProjectFile(m_currentProjFile);
    }
    if (!m_lmCommandFromConsole) {
        if (replace) {
            logLmCommand(QStringLiteral("paste_cell(%1, %2, True)")
                             .arg(SessionLog::pyQuote(groupName), SessionLog::pyQuote(tarLibName)));
        } else {
            logLmCommand(QStringLiteral("paste_cell(%1, %2)")
                             .arg(SessionLog::pyQuote(groupName), SessionLog::pyQuote(tarLibName)));
        }
    }
    info(tr("Pasted cell '%1' into library '%2'.").arg(groupName, tarLibName), false);
    return true;
}

bool MainWindow::lmPasteView(const QString &library,
                             const QString &cell,
                             bool replace,
                             QString *errorOut)
{
    if (!isViewCopied() || m_copyData.isEmpty()) {
        return lmFail(errorOut, tr("Copy buffer does not contain a view."));
    }
    const QString tarLibName = library.trimmed().isEmpty() ? getCurrentLibraryName() : library.trimmed();
    const QString tarGroupName = cell.trimmed().isEmpty() ? getCurrentGroupName() : cell.trimmed();
    if (refuseIfPdkLibraryLocked(tarLibName)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(tarLibName);
        }
        return false;
    }
    if (tarLibName.isEmpty() || tarGroupName.isEmpty()) {
        return lmFail(errorOut, tr("Select a target cell before pasting a view."));
    }

    QString cellDir = resolveCellDirectory(tarLibName, tarGroupName);
    if (cellDir.isEmpty() || !QFileInfo(cellDir).isDir()) {
        const QString libRoot = getLibraryPath(tarLibName);
        cellDir = QDir::toNativeSeparators(QDir(libRoot).filePath(tarGroupName));
        QDir().mkpath(cellDir);
    }
    if (!QFileInfo(cellDir).isDir()) {
        return lmFail(errorOut, tr("Cannot resolve target cell folder for '%1/%2'.")
                                          .arg(tarLibName, tarGroupName));
    }

    int pasted = 0;
    for (const QString &viewPath : m_copyData) {
        const QFileInfo srcFi(viewPath);
        if (!srcFi.exists()) {
            return lmFail(errorOut, tr("Copied view no longer exists:\n%1").arg(viewPath));
        }
        QString srcGroup;
        QString srcView;
        resolveCellViewFromPath(viewPath, &srcGroup, &srcView);

        QString destPath;
        if (srcFi.isDir() || isEmSetupViewName(srcView)) {
            destPath = emSetupDirPath(cellDir, tarGroupName);
        } else if (viewPath.endsWith(QStringLiteral(".room"), Qt::CaseInsensitive) && !srcView.isEmpty()) {
            destPath = QDir::toNativeSeparators(roomViewFilePath(cellDir, tarGroupName, srcView));
        } else {
            QString destName = srcFi.fileName();
            if (!srcGroup.isEmpty()
                && destName.startsWith(srcGroup + QLatin1Char('.'), Qt::CaseInsensitive)) {
                destName = tarGroupName + destName.mid(srcGroup.size());
            }
            destPath = QDir::toNativeSeparators(QDir(cellDir).filePath(destName));
        }

        if (emSetupPathsOverlap(viewPath, destPath)) {
            return lmFail(errorOut,
                          tr("Source and destination overlap. Nothing was changed:\n%1").arg(destPath));
        }
        if (QFileInfo::exists(destPath)) {
            if (!replace) {
                return lmFail(errorOut, tr("View already exists:\n%1").arg(destPath));
            }
            if (srcFi.isDir()) {
                QDir(destPath).removeRecursively();
            } else {
                QFile::remove(destPath);
            }
        }
        if (srcFi.isDir()) {
            copyDir(viewPath, destPath);
        } else if (!QFile::copy(viewPath, destPath)) {
            return lmFail(errorOut, tr("Failed to paste view '%1' to '%2'").arg(viewPath, destPath));
        }
        ++pasted;
    }

    if (pasted == 0) {
        return lmFail(errorOut, tr("Nothing was pasted."));
    }
    if (!m_lmCommandFromConsole) {
        if (replace) {
            logLmCommand(QStringLiteral("paste_view(%1, %2, True)")
                             .arg(SessionLog::pyQuote(tarLibName), SessionLog::pyQuote(tarGroupName)));
        } else {
            logLmCommand(QStringLiteral("paste_view(%1, %2)")
                             .arg(SessionLog::pyQuote(tarLibName), SessionLog::pyQuote(tarGroupName)));
        }
    }
    loadViews(tarLibName, tarGroupName);
    setStateChanged();
    if (!m_currentProjFile.isEmpty()) {
        saveProjectFile(m_currentProjFile);
    }
    return true;
}

bool MainWindow::lmDeleteLibrary(const QString &library, bool deleteFiles, QString *errorOut)
{
    if (library.isEmpty()) {
        return lmFail(errorOut, tr("delete_library() needs a library name."));
    }
    if (pdkMemberLibraryNames().contains(library)) {
        return lmFail(errorOut, tr("Refusing to delete PDK library '%1'.").arg(library));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    if (!getTreeItemByName(library)) {
        return lmFail(errorOut, tr("Library '%1' is not in the open project.").arg(library));
    }

    const QString libPath = getLibraryPath(library);
    for (int j = 0; j < m_ui->treeLibs->topLevelItemCount(); ++j) {
        QTreeWidgetItem *item = m_ui->treeLibs->topLevelItem(j);
        if (item && item->text(0) == library && !item->childCount()) {
            delete m_ui->treeLibs->takeTopLevelItem(j);
            break;
        }
    }
    removeLibraryPropertyKeys(library);
    if (deleteFiles && !libPath.isEmpty() && QFileInfo(libPath).exists()) {
        info(tr("Removing library '%1'").arg(libPath), false);
        if (!removeDir(libPath)) {
            return lmFail(errorOut, tr("Failed to remove library folder:\n%1").arg(libPath));
        }
    }
    setStateChanged();
    if (!m_currentProjFile.isEmpty()) {
        saveProjectFile(m_currentProjFile);
    }
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("delete_library(%1, %2)")
                         .arg(SessionLog::pyQuote(library),
                              deleteFiles ? QStringLiteral("True") : QStringLiteral("False")));
    }
    return true;
}

bool MainWindow::lmDeleteCell(const QString &library,
                              const QString &cell,
                              bool deleteFiles,
                              QString *errorOut)
{
    if (library.isEmpty() || cell.isEmpty()) {
        return lmFail(errorOut, tr("delete_cell() needs a library and a cell."));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    const QString libPath = getLibraryPath(library);
    if (deleteFiles) {
        const QString cellDir = QDir::toNativeSeparators(QDir(libPath).filePath(cell));
        const QFileInfo cellInfo(cellDir);
        if (cellInfo.isSymLink() || cellInfo.isDir()) {
            info(tr("Removing cell '%1'").arg(cellDir), false);
            if (!removeDir(cellDir)) {
                return lmFail(errorOut, tr("Failed to remove cell folder:\n%1").arg(cellDir));
            }
        }
    }
    removeCellPropertyKeys(library, cell);
    if (getCurrentLibraryName() == library) {
        const QList<QListWidgetItem *> items = m_ui->listGroups->findItems(cell, Qt::MatchExactly);
        for (QListWidgetItem *item : items) {
            delete m_ui->listGroups->takeItem(m_ui->listGroups->row(item));
        }
        if (getCurrentGroupName() == cell) {
            m_ui->listViews->clear();
        }
    }
    setStateChanged();
    if (!m_currentProjFile.isEmpty()) {
        saveProjectFile(m_currentProjFile);
    }
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("delete_cell(%1, %2, %3)")
                         .arg(SessionLog::pyQuote(library),
                              SessionLog::pyQuote(cell),
                              deleteFiles ? QStringLiteral("True") : QStringLiteral("False")));
    }
    return true;
}

bool MainWindow::lmDeleteView(const QString &library,
                              const QString &cell,
                              const QString &view,
                              bool deleteFiles,
                              QString *errorOut)
{
    if (library.isEmpty() || cell.isEmpty() || view.isEmpty()) {
        return lmFail(errorOut, tr("delete_view() needs a library, cell, and view."));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    const QString viewPath = getViewPath(library, cell, view);
    if (deleteFiles && !viewPath.isEmpty() && QFileInfo(viewPath).exists()) {
        info(tr("Removing view '%1'").arg(viewPath), false);
        const QFileInfo fi(viewPath);
        if (fi.isDir()) {
            QDir(viewPath).removeRecursively();
        } else {
            QFile::remove(viewPath);
        }
    }
    const QString key = getLibraryKeyPrefix() + library + "/" + cell + "/" + view;
    if (m_properties->exists(key)) {
        m_properties->remove(key);
    }
    if (getCurrentLibraryName() == library && getCurrentGroupName() == cell) {
        loadViews(library, cell);
    }
    setStateChanged();
    if (!m_currentProjFile.isEmpty()) {
        saveProjectFile(m_currentProjFile);
    }
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("delete_view(%1, %2, %3, %4)")
                         .arg(SessionLog::pyQuote(library),
                              SessionLog::pyQuote(cell),
                              SessionLog::pyQuote(view),
                              deleteFiles ? QStringLiteral("True") : QStringLiteral("False")));
    }
    return true;
}

bool MainWindow::lmRenameLibrary(const QString &oldName, const QString &newName, QString *errorOut)
{
    if (oldName.isEmpty() || newName.isEmpty()) {
        return lmFail(errorOut, tr("rename_library() needs the current and new names."));
    }
    if (pdkMemberLibraryNames().contains(oldName)) {
        return lmFail(errorOut,
                      tr("Cannot rename PDK library '%1' (would modify the PDK on disk).").arg(oldName));
    }
    QString err;
    if (!renameLibraryInternal(oldName, newName, &err)) {
        return lmFail(errorOut, err.isEmpty() ? tr("Failed to rename library.") : err);
    }
    loadLibraries();
    applyPdkTreeGrouping();
    if (QTreeWidgetItem *renamed = getTreeItemByName(newName)) {
        m_ui->treeLibs->setCurrentItem(renamed);
        populateLibraryBrowser(newName);
    }
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("rename_library(%1, %2)")
                         .arg(SessionLog::pyQuote(oldName), SessionLog::pyQuote(newName)));
    }
    info(tr("Library '%1' renamed to '%2'.").arg(oldName, newName), false);
    return true;
}

void MainWindow::unwatchPathsUnder(const QString &rootPath)
{
    if (!m_coreLockWatcher || rootPath.isEmpty()) {
        return;
    }
    const QString prefix = QDir::fromNativeSeparators(QFileInfo(rootPath).absoluteFilePath());
    const QStringList watched = m_coreLockWatcher->directories() + m_coreLockWatcher->files();
    for (const QString &watchedPath : watched) {
        const QString normalized = QDir::fromNativeSeparators(QFileInfo(watchedPath).absoluteFilePath());
        if (normalized.compare(prefix, Qt::CaseInsensitive) == 0
            || normalized.startsWith(prefix + QLatin1Char('/'), Qt::CaseInsensitive)) {
            m_coreLockWatcher->removePath(watchedPath);
        }
    }
}

bool MainWindow::renameRoomCellIdentity(const QString &roomPath,
                                        const QString &oldName,
                                        const QString &newName,
                                        QString *errorOut)
{
#ifdef LIBMAN_NO_ROOM
    Q_UNUSED(roomPath);
    Q_UNUSED(oldName);
    Q_UNUSED(newName);
    Q_UNUSED(errorOut);
    return true;
#else
    if (!QFileInfo::exists(roomPath)) {
        return true;
    }
    try {
        room::Database db = room::Database::loadFromFile(roomPath.toStdString());
        room::Cell *cell = db.lib().findCell(oldName.toStdString());
        if (!cell) {
            return true;
        }
        if (db.lib().findCell(newName.toStdString())) {
            return lmFail(errorOut, tr("ROOM file already contains cell '%1':\n%2").arg(newName, roomPath));
        }
        db.lib().renameCell(*cell, newName.toStdString());
        db.saveToFile(roomPath.toStdString(), db.fileView());
        return true;
    } catch (const std::exception &ex) {
        return lmFail(errorOut, tr("Failed to update ROOM cell name in %1: %2")
                                    .arg(roomPath, QString::fromUtf8(ex.what())));
    }
#endif
}

bool MainWindow::lmRenameCell(const QString &library,
                              const QString &cell,
                              const QString &newName,
                              bool updateInstances,
                              QString *errorOut)
{
    if (library.isEmpty() || cell.isEmpty() || newName.isEmpty()) {
        return lmFail(errorOut, tr("rename_cell() needs a library, the current cell, and the new name."));
    }
    if (!validLmName(cell) || !validLmName(newName)) {
        return lmFail(errorOut, tr("Cell name must not contain path separators."));
    }
    if (cell == newName) {
        return lmFail(errorOut, tr("Cell '%1' already has that name.").arg(cell));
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

    const QString oldDir = QDir::toNativeSeparators(QDir(libPath).filePath(cell));
    const QString newDir = QDir::toNativeSeparators(QDir(libPath).filePath(newName));
    const bool hadDir = QFileInfo(oldDir).isDir();
    const QStringList knownCells = getCurrentGroups(library);
    if (!hadDir && !knownCells.contains(cell) && !discoverCellNamesFromDisk(library).contains(cell)) {
        return lmFail(errorOut, tr("Cell '%1' is not in library '%2'.").arg(cell, library));
    }
    if (knownCells.contains(newName) || QFileInfo(newDir).exists()) {
        return lmFail(errorOut, tr("Cell '%1' already exists in library '%2'.").arg(newName, library));
    }

    unwatchPathsUnder(oldDir);
    unwatchPathsUnder(libPath);

    if (hadDir) {
        if (!QDir().rename(oldDir, newDir)) {
            syncCoreLockWatches();
            return lmFail(errorOut, tr("Failed to rename folder:\n%1\nto\n%2").arg(oldDir, newDir));
        }
    }

    QString renameError;
    const QString scanDir = hadDir ? newDir : libPath;
    if (!renamePrefixedEntries(scanDir, cell, newName, &renameError)
        || (hadDir && !renamePrefixedEntries(libPath, cell, newName, &renameError))) {
        syncCoreLockWatches();
        return lmFail(errorOut, renameError);
    }

    const QDir roomDir(scanDir);
    const QFileInfoList roomFiles = roomDir.entryInfoList(QStringList() << QStringLiteral("*.room"), QDir::Files);
    for (const QFileInfo &roomFile : roomFiles) {
        QString groupName;
        QString viewName;
        if (!resolveCellViewFromPath(roomFile.absoluteFilePath(), &groupName, &viewName) || groupName != newName) {
            continue;
        }
        if (!renameRoomCellIdentity(roomFile.absoluteFilePath(), cell, newName, errorOut)) {
            syncCoreLockWatches();
            return false;
        }
    }

    const QString oldPrefix = getLibraryKeyPrefix() + library + QLatin1Char('/') + cell + QLatin1Char('/');
    const QString newPrefix = getLibraryKeyPrefix() + library + QLatin1Char('/') + newName + QLatin1Char('/');
    struct Migration {
        QString key;
        QString value;
    };
    QVector<Migration> migrations;
    QStringList keysToRemove;
    const QMap<QString, PropertyItem *> propItems = m_properties->getMap();
    for (auto it = propItems.constBegin(); it != propItems.constEnd(); ++it) {
        const QString key = it.key();
        QString value = m_properties->get<QString>(key);
        const QString rewritten = rewriteStoredCellPath(value, libPath, cell, newName);
        if (key.startsWith(oldPrefix)) {
            keysToRemove << key;
            migrations.push_back({newPrefix + key.mid(oldPrefix.size()), rewritten});
        } else if (rewritten != value) {
            m_properties->set(key, rewritten);
        }
    }
    for (const QString &key : keysToRemove) {
        m_properties->remove(key);
    }
    for (const Migration &migration : migrations) {
        m_properties->set(migration.key, migration.value);
    }

    const QFileInfoList groups = QDir(libPath).entryInfoList(QStringList() << QStringLiteral("*.group"), QDir::Files);
    for (const QFileInfo &groupFile : groups) {
        QFile file(groupFile.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        const QString original = QString::fromUtf8(file.readAll());
        file.close();
        QString updated = original;
        const QStringList lines = original.split(QLatin1Char('\n'));
        QStringList outLines;
        bool changed = false;
        for (QString line : lines) {
            const bool cr = line.endsWith(QLatin1Char('\r'));
            if (cr) {
                line.chop(1);
            }
            QStringList tokens = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            bool lineChanged = false;
            for (QString &token : tokens) {
                if (token == cell) {
                    token = newName;
                    lineChanged = true;
                }
            }
            if (lineChanged) {
                changed = true;
                line = tokens.join(QLatin1Char(' '));
            }
            if (cr) {
                line.append(QLatin1Char('\r'));
            }
            outLines << line;
        }
        if (!changed) {
            continue;
        }
        updated = outLines.join(QLatin1Char('\n'));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            syncCoreLockWatches();
            return lmFail(errorOut, tr("Failed to update category file:\n%1").arg(groupFile.absoluteFilePath()));
        }
        QTextStream out(&file);
        out << updated;
        file.close();
    }

    if (!m_currentProjFile.isEmpty()) {
        saveProjectFileQuiet(m_currentProjFile);
    } else {
        setStateChanged();
    }

    if (updateInstances) {
        if (!updateRoomInstancesAfterCellRename(library, cell, newName, errorOut)) {
            syncCoreLockWatches();
            return false;
        }
    }
    reportNativeFilesKeepingCellName(library, cell);

    if (getCurrentLibraryName() == library) {
        loadGroups(library);
        lmSelect(library, newName, QString(), errorOut);
    }
    syncCoreLockWatches();

    if (!m_lmCommandFromConsole) {
        if (updateInstances) {
            logLmCommand(QStringLiteral("rename_cell(%1, %2, %3)")
                             .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(cell), SessionLog::pyQuote(newName)));
        } else {
            logLmCommand(QStringLiteral("rename_cell(%1, %2, %3, False)")
                             .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(cell), SessionLog::pyQuote(newName)));
        }
    }
    info(tr("Cell '%1' renamed to '%2'.").arg(cell, newName), false);
    return true;
}

bool MainWindow::updateRoomInstancesAfterCellRename(const QString &library,
                                                    const QString &oldName,
                                                    const QString &newName,
                                                    QString *errorOut)
{
#ifdef LIBMAN_NO_ROOM
    Q_UNUSED(library);
    Q_UNUSED(oldName);
    Q_UNUSED(newName);
    Q_UNUSED(errorOut);
    info(tr("ROOM instance update skipped: this build has no ROOM."), false);
    return true;
#else
    const QString libPath = getLibraryPath(library);
    if (libPath.isEmpty()) {
        return true;
    }

    QStringList roomFiles;
    QDirIterator it(libPath, QStringList() << QStringLiteral("*.room"), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QString groupName;
        QString viewName;
        if (!resolveCellViewFromPath(path, &groupName, &viewName)) {
            continue;
        }
        const QString view = viewName.trimmed().toLower();
        if (view != QLatin1String("schematic") && view != QLatin1String("layout")
            && view != QLatin1String("symbol")) {
            continue;
        }
        roomFiles << path;
    }

    const std::string oldMaster = oldName.toStdString();
    const std::string newMaster = newName.toStdString();
    for (const QString &roomPath : roomFiles) {
        try {
            room::Database db = room::Database::loadFromFile(roomPath.toStdString());
            bool changed = false;
            for (room::Cell &designCell : db.lib().cells()) {
                for (room::CellContent &content : designCell.contents()) {
                    for (room::Instance &instance : content.block().instances()) {
                        if (instance.cellName() == oldMaster) {
                            instance.setCellName(newMaster);
                            changed = true;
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

void MainWindow::reportNativeFilesKeepingCellName(const QString &library, const QString &oldName)
{
    const QString libPath = getLibraryPath(library);
    if (libPath.isEmpty() || oldName.isEmpty()) {
        return;
    }

    const QByteArray needle = oldName.toUtf8();
    QStringList leftovers;
    QDirIterator it(libPath, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QString suffix = QFileInfo(path).suffix().trimmed().toLower();
        if (suffix != QLatin1String("gds") && suffix != QLatin1String("gdsii")
            && suffix != QLatin1String("gds2") && suffix != QLatin1String("oas")
            && suffix != QLatin1String("oasis") && suffix != QLatin1String("sch")
            && suffix != QLatin1String("sym") && suffix != QLatin1String("qsch")) {
            continue;
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray bytes = file.readAll();
        if (bytes.contains(needle)) {
            leftovers << QDir::fromNativeSeparators(path);
        }
    }
    if (!leftovers.isEmpty()) {
        leftovers.sort();
        info(tr("Native files still using '%1': %2").arg(oldName, leftovers.join(QStringLiteral(", "))), false);
    }
}

bool MainWindow::lmRenameView(const QString &library,
                              const QString &cell,
                              const QString &view,
                              const QString &newName,
                              QString *errorOut)
{
    if (library.isEmpty() || cell.isEmpty() || view.isEmpty() || newName.isEmpty()) {
        return lmFail(errorOut, tr("rename_view() needs a library, cell, the current view, and the new name."));
    }
    if (!validLmName(view) || !validLmName(newName)) {
        return lmFail(errorOut, tr("View name must not contain path separators."));
    }
    if (view.compare(newName, Qt::CaseInsensitive) == 0) {
        return lmFail(errorOut, tr("View '%1' already has that name.").arg(view));
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    if (getCurrentViews(library, cell).contains(newName)) {
        return lmFail(errorOut, tr("View '%1' already exists.").arg(newName));
    }

    const QString oldPath = getViewPath(library, cell, view);
    if (oldPath.isEmpty() || !QFileInfo(oldPath).exists()) {
        return lmFail(errorOut, tr("View '%1' was not found in %2/%3.").arg(view, library, cell));
    }

    const QString cellDir = QFileInfo(oldPath).absolutePath();
    QString newPath;
    if (isEmSetupViewName(newName)) {
        newPath = emSetupDirPath(cellDir, cell);
    } else if (isRoomViewName(newName) || oldPath.endsWith(QStringLiteral(".room"), Qt::CaseInsensitive)) {
        if (!isRoomViewName(newName)) {
            return lmFail(errorOut, tr("ROOM view '%1' can only be renamed to a ROOM view name.").arg(view));
        }
        newPath = roomViewFilePath(cellDir, cell, newName);
    } else if (QFileInfo(oldPath).isDir()) {
        newPath = QDir(cellDir).filePath(cell + QLatin1Char('.') + newName);
    } else {
        newPath = QDir(cellDir).filePath(cell + QLatin1Char('.') + newName);
    }
    newPath = QDir::toNativeSeparators(QFileInfo(newPath).absoluteFilePath());
    if (QFileInfo::exists(newPath)) {
        return lmFail(errorOut, tr("Target already exists:\n%1").arg(newPath));
    }

    unwatchPathsUnder(oldPath);
    const bool renamed = QFileInfo(oldPath).isDir() ? QDir().rename(oldPath, newPath)
                                                    : QFile::rename(oldPath, newPath);
    if (!renamed) {
        syncCoreLockWatches();
        return lmFail(errorOut, tr("Failed to rename:\n%1\nto\n%2").arg(oldPath, newPath));
    }

    const QString oldKey = getLibraryKeyPrefix() + library + QLatin1Char('/') + cell + QLatin1Char('/') + view;
    const QString newKey = getLibraryKeyPrefix() + library + QLatin1Char('/') + cell + QLatin1Char('/') + newName;
    if (m_properties->exists(oldKey)) {
        m_properties->remove(oldKey);
    }
    m_properties->set(newKey, newPath);

    const QMap<QString, PropertyItem *> propItems = m_properties->getMap();
    for (auto it = propItems.constBegin(); it != propItems.constEnd(); ++it) {
        const QString value = m_properties->get<QString>(it.key());
        if (QDir::fromNativeSeparators(value).compare(QDir::fromNativeSeparators(oldPath), Qt::CaseInsensitive) == 0) {
            m_properties->set(it.key(), newPath);
        }
    }

    if (!m_currentProjFile.isEmpty()) {
        saveProjectFileQuiet(m_currentProjFile);
    } else {
        setStateChanged();
    }
    if (getCurrentLibraryName() == library && getCurrentGroupName() == cell) {
        loadViews(library, cell);
        lmSelect(library, cell, newName, errorOut);
    }
    syncCoreLockWatches();

    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("rename_view(%1, %2, %3, %4)")
                         .arg(SessionLog::pyQuote(library),
                              SessionLog::pyQuote(cell),
                              SessionLog::pyQuote(view),
                              SessionLog::pyQuote(newName)));
    }
    info(tr("View '%1' renamed to '%2'.").arg(view, newName), false);
    return true;
}

bool MainWindow::lmCreateLibrary(const QString &library, const QString &path, QString *errorOut)
{
    if (library.isEmpty() || path.isEmpty()) {
        return lmFail(errorOut, tr("create_library() needs a library name and a directory."));
    }
    if (m_currentProjFile.isEmpty()) {
        return lmFail(errorOut, tr("No project file open."));
    }
    if (getTreeItemByName(library)) {
        return lmFail(errorOut, tr("Library '%1' already exists.").arg(library));
    }
    const QString absPath = QFileInfo(path).absoluteFilePath();
    if (!QDir().mkpath(absPath)) {
        return lmFail(errorOut, tr("Failed to create library directory:\n%1").arg(absPath));
    }

    QTreeWidgetItem *item = new QTreeWidgetItem;
    item->setText(0, library);
    m_ui->treeLibs->addTopLevelItem(item);
    setLibraryRootDirectory(library, absPath);
    m_ui->treeLibs->setCurrentItem(item);
    populateLibraryBrowser(library);
    saveProjectFile(m_currentProjFile);
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("create_library(%1, %2)")
                         .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(absPath)));
    }
    return true;
}

bool MainWindow::lmCreateCell(const QString &library, const QString &cell, QString *errorOut)
{
    if (library.isEmpty() || cell.isEmpty()) {
        return lmFail(errorOut, tr("create_cell() needs a library and a cell."));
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
    const QString cellDir = QDir::toNativeSeparators(QDir(libPath).filePath(cell));
    if (!QDir().mkpath(cellDir)) {
        return lmFail(errorOut, tr("Failed to create cell directory '%1'.").arg(cellDir));
    }
    if (!lmSelect(library, QString(), QString(), errorOut)) {
        return false;
    }
    if (m_ui->listGroups->findItems(cell, Qt::MatchExactly).isEmpty()) {
        m_ui->listGroups->addItem(cell);
        m_ui->listGroups->sortItems();
    }
    lmSelect(library, cell, QString(), errorOut);
    setStateChanged();
    if (!m_lmCommandFromConsole) {
        logLmCommand(QStringLiteral("create_cell(%1, %2)")
                         .arg(SessionLog::pyQuote(library), SessionLog::pyQuote(cell)));
    }
    return true;
}

bool MainWindow::lmCreateView(const QString &library,
                              const QString &cell,
                              const QString &view,
                              QString *errorOut)
{
    if (library.isEmpty() || cell.isEmpty() || view.isEmpty()) {
        return lmFail(errorOut, tr("create_view() needs a library, cell, and view."));
    }
    if (!lmSelect(library, cell, QString(), errorOut)) {
        return false;
    }
    if (refuseIfPdkLibraryLocked(library)) {
        if (errorOut) {
            *errorOut = tr("PDK library '%1' is locked.").arg(library);
        }
        return false;
    }
    if (getCurrentViews(library, cell).contains(view)) {
        return lmFail(errorOut, tr("View '%1' already exists.").arg(view));
    }

    const QString kind = view.trimmed().toLower();
    if (kind == QLatin1String("layout") || kind == QLatin1String("schematic")
        || kind == QLatin1String("symbol")) {
        createCoreView(kind);
    } else if (kind == QLatin1String("gds")) {
        addNewGdsView();
    } else if (kind == QLatin1String("oas")) {
        addNewOasView();
    } else if (kind == QLatin1String("lstr")) {
        addNewLStreamView();
    } else if (kind == QLatin1String("spice")) {
        addNewSpiceView();
    } else if (kind == QLatin1String("emsetup")) {
        addNewEmSetupView();
    } else {
        return lmFail(errorOut, tr("View '%1' is not supported.").arg(view));
    }

    if (!getCurrentViews(library, cell).contains(view) && getViewPath(library, cell, view).isEmpty()) {
        return lmFail(errorOut, tr("Failed to create view '%1'.").arg(view));
    }
    return true;
}

namespace {

bool commandLooksComplete(const QString &text)
{
    int depth = 0;
    QChar quote;
    bool escape = false;
    for (const QChar ch : text) {
        if (!quote.isNull()) {
            if (escape) {
                escape = false;
            } else if (ch == QLatin1Char('\\')) {
                escape = true;
            } else if (ch == quote) {
                quote = QChar();
            }
            continue;
        }
        if (ch == QLatin1Char('\'') || ch == QLatin1Char('"')) {
            quote = ch;
        } else if (ch == QLatin1Char('(') || ch == QLatin1Char('[') || ch == QLatin1Char('{')) {
            ++depth;
        } else if (ch == QLatin1Char(')') || ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
            --depth;
        }
    }
    const QString trimmed = text.trimmed();
    return quote.isNull() && depth <= 0 && !trimmed.endsWith(QLatin1Char('\\'))
        && !trimmed.endsWith(QLatin1Char(':'));
}

QStringList sessionLogCommands(const QString &text)
{
    QStringList commands;
    QString buffer;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        if (!line.startsWith(QLatin1String("\\i "))) {
            if (!buffer.isEmpty()) {
                commands << buffer;
                buffer.clear();
            }
            continue;
        }
        const QString piece = line.mid(3);
        if (buffer.isEmpty()) {
            buffer = piece;
        } else {
            buffer += QLatin1Char('\n') + piece;
        }
        if (commandLooksComplete(buffer)) {
            commands << buffer;
            buffer.clear();
        }
    }
    if (!buffer.isEmpty()) {
        commands << buffer;
    }
    return commands;
}

QStringList splitPythonArgs(const QString &argText, QString *errorOut)
{
    QStringList args;
    QString current;
    QChar quote;
    bool escape = false;
    int depth = 0;
    for (int i = 0; i < argText.size(); ++i) {
        const QChar ch = argText.at(i);
        if (!quote.isNull()) {
            current += ch;
            if (escape) {
                escape = false;
            } else if (ch == QLatin1Char('\\')) {
                escape = true;
            } else if (ch == quote) {
                quote = QChar();
            }
            continue;
        }
        if (ch == QLatin1Char('\'') || ch == QLatin1Char('"')) {
            quote = ch;
            current += ch;
        } else if (ch == QLatin1Char('(') || ch == QLatin1Char('[') || ch == QLatin1Char('{')) {
            ++depth;
            current += ch;
        } else if (ch == QLatin1Char(')') || ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
            --depth;
            current += ch;
        } else if (ch == QLatin1Char(',') && depth == 0) {
            args << current.trimmed();
            current.clear();
        } else {
            current += ch;
        }
    }
    if (!quote.isNull() || depth != 0) {
        if (errorOut) {
            *errorOut = QStringLiteral("Unbalanced arguments in replay command.");
        }
        return {};
    }
    if (!current.trimmed().isEmpty() || !args.isEmpty()) {
        args << current.trimmed();
    }
    return args;
}

QString unquotePython(const QString &token, bool *ok)
{
    const QString text = token.trimmed();
    if (text.size() >= 2
        && ((text.startsWith(QLatin1Char('\'')) && text.endsWith(QLatin1Char('\'')))
            || (text.startsWith(QLatin1Char('"')) && text.endsWith(QLatin1Char('"'))))) {
        QString inner = text.mid(1, text.size() - 2);
        inner.replace(QStringLiteral("\\'"), QStringLiteral("'"));
        inner.replace(QStringLiteral("\\\""), QStringLiteral("\""));
        inner.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
        inner.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
        if (ok) {
            *ok = true;
        }
        return inner;
    }
    if (ok) {
        *ok = false;
    }
    return text;
}

bool pythonFlag(const QString &token, bool *ok)
{
    const QString text = token.trimmed();
    if (text == QLatin1String("True") || text == QLatin1String("true") || text == QLatin1String("1")) {
        if (ok) {
            *ok = true;
        }
        return true;
    }
    if (text == QLatin1String("False") || text == QLatin1String("false") || text == QLatin1String("0")) {
        if (ok) {
            *ok = true;
        }
        return false;
    }
    if (ok) {
        *ok = false;
    }
    return false;
}

bool parseLmReplayCommand(const QString &command, QJsonObject *cmdOut, QString *errorOut)
{
    static const QRegularExpression callRe(
        QStringLiteral("^([A-Za-z_][A-Za-z0-9_]*)\\s*\\((.*)\\)\\s*$"),
        QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch match = callRe.match(command.trimmed());
    if (!match.hasMatch()) {
        return false;
    }
    const QString name = match.captured(1);
    static const QSet<QString> known = {
        QStringLiteral("select"), QStringLiteral("copy_library"), QStringLiteral("copy_cell"),
        QStringLiteral("copy_view"), QStringLiteral("paste_library"), QStringLiteral("paste_cell"),
        QStringLiteral("paste_view"), QStringLiteral("delete_library"), QStringLiteral("delete_cell"),
        QStringLiteral("delete_view"), QStringLiteral("rename_library"), QStringLiteral("rename_cell"),
        QStringLiteral("rename_view"), QStringLiteral("create_library"),
        QStringLiteral("create_cell"), QStringLiteral("create_view"),
        QStringLiteral("category_create"), QStringLiteral("category_set_cells"),
        QStringLiteral("category_rename"), QStringLiteral("category_delete"),
        QStringLiteral("hierarchy_walk"), QStringLiteral("copy_wizard"),
        QStringLiteral("change_references"), QStringLiteral("delete_by_view")
    };
    if (!known.contains(name)) {
        return false;
    }

    QString splitError;
    const QStringList args = splitPythonArgs(match.captured(2), &splitError);
    if (!splitError.isEmpty()) {
        if (errorOut) {
            *errorOut = splitError;
        }
        return false;
    }

    auto textArg = [&](int index) -> QString {
        if (index >= args.size() || args.at(index).isEmpty()) {
            return QString();
        }
        bool ok = false;
        const QString value = unquotePython(args.at(index), &ok);
        return ok ? value : args.at(index).trimmed();
    };
    auto flagArg = [&](int index, bool fallback) -> bool {
        if (index >= args.size() || args.at(index).isEmpty()) {
            return fallback;
        }
        bool ok = false;
        const bool value = pythonFlag(args.at(index), &ok);
        return ok ? value : fallback;
    };
    auto listArg = [&](int index) -> QJsonArray {
        QJsonArray array;
        if (index >= args.size() || args.at(index).isEmpty()) {
            return array;
        }
        QString token = args.at(index).trimmed();
        if (token.startsWith(QLatin1Char('[')) && token.endsWith(QLatin1Char(']'))) {
            token = token.mid(1, token.size() - 2);
        }
        QString splitError;
        const QStringList parts = splitPythonArgs(token, &splitError);
        if (!splitError.isEmpty()) {
            const QStringList names = token.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts);
            for (const QString &name : names) {
                array.append(name.trimmed());
            }
            return array;
        }
        for (const QString &part : parts) {
            bool ok = false;
            const QString value = unquotePython(part, &ok);
            array.append(ok ? value : part.trimmed());
        }
        return array;
    };

    QJsonObject cmd;
    cmd.insert(QStringLiteral("cmd"), name);
    if (name == QLatin1String("select")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("cell"), textArg(1));
        cmd.insert(QStringLiteral("view"), textArg(2));
    } else if (name == QLatin1String("copy_library") || name == QLatin1String("delete_library")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        if (name == QLatin1String("delete_library")) {
            cmd.insert(QStringLiteral("delete_files"), flagArg(1, true));
        }
    } else if (name == QLatin1String("copy_cell") || name == QLatin1String("create_cell")
               || name == QLatin1String("delete_cell")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("cell"), textArg(1));
        if (name == QLatin1String("delete_cell")) {
            cmd.insert(QStringLiteral("delete_files"), flagArg(2, true));
        }
    } else if (name == QLatin1String("copy_view") || name == QLatin1String("create_view")
               || name == QLatin1String("delete_view")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("cell"), textArg(1));
        cmd.insert(QStringLiteral("view"), textArg(2));
        if (name == QLatin1String("delete_view")) {
            cmd.insert(QStringLiteral("delete_files"), flagArg(3, true));
        }
    } else if (name == QLatin1String("paste_library") || name == QLatin1String("rename_library")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("new_name"), textArg(1));
    } else if (name == QLatin1String("rename_cell")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("cell"), textArg(1));
        cmd.insert(QStringLiteral("new_name"), textArg(2));
        cmd.insert(QStringLiteral("update_instances"), flagArg(3, true));
    } else if (name == QLatin1String("rename_view")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("cell"), textArg(1));
        cmd.insert(QStringLiteral("view"), textArg(2));
        cmd.insert(QStringLiteral("new_name"), textArg(3));
    } else if (name == QLatin1String("paste_cell")) {
        cmd.insert(QStringLiteral("cell"), textArg(0));
        cmd.insert(QStringLiteral("dest_library"), textArg(1));
        cmd.insert(QStringLiteral("replace"), flagArg(2, false));
    } else if (name == QLatin1String("paste_view")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("cell"), textArg(1));
        cmd.insert(QStringLiteral("replace"), flagArg(2, false));
    } else if (name == QLatin1String("create_library")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("path"), textArg(1));
    } else if (name == QLatin1String("category_create")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("name"), textArg(1));
    } else if (name == QLatin1String("category_set_cells")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("category"), textArg(1));
        cmd.insert(QStringLiteral("cells"), listArg(2));
    } else if (name == QLatin1String("category_rename")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("category"), textArg(1));
        cmd.insert(QStringLiteral("new_name"), textArg(2));
    } else if (name == QLatin1String("category_delete")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("category"), textArg(1));
        cmd.insert(QStringLiteral("delete_files"), flagArg(2, true));
    } else if (name == QLatin1String("hierarchy_walk")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("cell"), textArg(1));
        cmd.insert(QStringLiteral("view"), textArg(2));
        cmd.insert(QStringLiteral("skip_libraries"), listArg(3));
    } else if (name == QLatin1String("copy_wizard")) {
        cmd.insert(QStringLiteral("mode"), textArg(0));
        cmd.insert(QStringLiteral("library"), textArg(1));
        cmd.insert(QStringLiteral("dest_library"), textArg(2));
        cmd.insert(QStringLiteral("cell"), textArg(3));
        cmd.insert(QStringLiteral("view"), textArg(4));
        cmd.insert(QStringLiteral("new_name"), textArg(5));
        cmd.insert(QStringLiteral("views"), listArg(6));
        cmd.insert(QStringLiteral("skip_libraries"), listArg(7));
        cmd.insert(QStringLiteral("cell_filter"), textArg(8));
        cmd.insert(QStringLiteral("view_filter"), textArg(9));
        cmd.insert(QStringLiteral("update_instances"), textArg(10));
        cmd.insert(QStringLiteral("replace"), flagArg(11, false));
    } else if (name == QLatin1String("change_references")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("from_cell"), textArg(1));
        cmd.insert(QStringLiteral("to_cell"), textArg(2));
    } else if (name == QLatin1String("delete_by_view")) {
        cmd.insert(QStringLiteral("library"), textArg(0));
        cmd.insert(QStringLiteral("cell_filter"), textArg(1));
        cmd.insert(QStringLiteral("view_filter"), textArg(2));
        cmd.insert(QStringLiteral("delete_files"), flagArg(3, true));
    }
    if (cmdOut) {
        *cmdOut = cmd;
    }
    return true;
}

} // namespace

bool MainWindow::replaySessionLog(const QString &path, QString *errorOut)
{
    if (m_replayingSessionLog) {
        return lmFail(errorOut, tr("replay() is already running."));
    }
    const QString absPath = QFileInfo(path).absoluteFilePath();
    QFile file(absPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return lmFail(errorOut, tr("Cannot read log file:\n%1").arg(absPath));
    }
    const QStringList commands = sessionLogCommands(QString::fromUtf8(file.readAll()));
    file.close();

    m_replayingSessionLog = true;
    info(tr("Replaying %1").arg(QDir::fromNativeSeparators(absPath)), false);
    bool ok = true;
    for (const QString &command : commands) {
        const QString trimmed = command.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1String("replay("))) {
            continue;
        }

        bool commandOk = false;
        QString commandError;
        if (m_pythonConsole && m_pythonConsole->isRunning()) {
            echoPythonCode(trimmed);
            bool finishedOk = false;
            bool gotFinished = false;
            QEventLoop loop;
            QTimer timeout;
            timeout.setSingleShot(true);
            const QMetaObject::Connection finishedConn = QObject::connect(
                m_pythonConsole, &PythonConsole::commandFinished, &loop,
                [&](bool finished) {
                    finishedOk = finished;
                    gotFinished = true;
                    loop.quit();
                });
            QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
            timeout.start(60000);
            m_pythonConsole->execute(trimmed);
            loop.exec();
            QObject::disconnect(finishedConn);
            commandOk = gotFinished && finishedOk;
            if (!commandOk) {
                commandError = gotFinished ? tr("Replay stopped on error.")
                                           : tr("Replay timed out.");
            }
        } else {
            QJsonObject cmd;
            if (!parseLmReplayCommand(trimmed, &cmd, &commandError)) {
                if (commandError.isEmpty()) {
                    commandError = tr("Replay needs the Command Line for: %1").arg(trimmed);
                }
                commandOk = false;
            } else {
                logLmCommand(trimmed);
                commandOk = executeLmCommand(cmd, &commandError);
            }
        }

        if (!commandOk) {
            ok = false;
            if (errorOut) {
                *errorOut = commandError;
            }
            error(tr("Replay stopped: %1").arg(commandError.isEmpty() ? trimmed : commandError), false);
            break;
        }
    }
    m_replayingSessionLog = false;
    if (ok) {
        info(tr("Replay finished."), false);
    }
    return ok;
}
