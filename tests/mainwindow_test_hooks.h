#ifndef MAINWINDOW_TEST_HOOKS_H
#define MAINWINDOW_TEST_HOOKS_H

#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QListWidget>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFragment>
#include <QMap>
#include <QPair>
#include <QStringList>
#include <QJsonObject>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>

/*!
 * \brief Test-only accessors for private MainWindow helpers (LIBMAN_TESTING builds).
 */
class MainWindowTestHooks
{
public:
    static bool removeDir(MainWindow *w, const QString &dirName)
    {
        return w->removeDir(dirName);
    }

    static void copyDir(MainWindow *w, const QString &sourceFolder, const QString &destFolder)
    {
        w->copyDir(sourceFolder, destFolder);
    }

    static QString expandShellVariables(MainWindow *w, const QString &path)
    {
        return w->expandShellVariables(path);
    }

    static QString detectViewFromPath(MainWindow *w, const QString &filePath)
    {
        return w->detectViewFromPath(filePath);
    }

    static QString generateCopyName(MainWindow *w,
                                    const QString &name,
                                    const QString &path,
                                    const QString &suffix)
    {
        return w->generateCopyName(name, path, suffix);
    }

    static QString getViewPath(MainWindow *w,
                               const QString &libName,
                               const QString &groupName,
                               const QString &viewName)
    {
        return w->getViewPath(libName, groupName, viewName);
    }

    static QString getCurrentViewFilePath(MainWindow *w, const QString &viewName)
    {
        return w->getCurrentViewFilePath(viewName);
    }

    static QString findRepresentativeLibraryFile(MainWindow *w, const QString &libName)
    {
        return w->findRepresentativeLibraryFile(libName);
    }

    static QMap<QString, QStringList> getSupportedViewsByTool(MainWindow *w)
    {
        return w->getSupportedViewsByTool();
    }

    static QString getLibraryPath(MainWindow *w, const QString &libName)
    {
        return w->getLibraryPath(libName);
    }

    static void setLibraryRootDirectory(MainWindow *w,
                                      const QString &libName,
                                      const QString &dirPath)
    {
        w->setLibraryRootDirectory(libName, dirPath);
    }

    static bool importCellViewFile(MainWindow *w,
                                   const QString &libName,
                                   const QString &srcFilePath)
    {
        return w->importCellViewFile(libName, srcFilePath);
    }

    static void loadDocuments(MainWindow *w, const QString &libPath)
    {
        w->loadDocuments(libPath);
    }

    static void loadCategories(MainWindow *w, const QString &libPath)
    {
        w->loadCategories(libPath);
    }

    static void loadCombinedLibs(MainWindow *w, const QMap<QString, QStringList> &combinedLibs)
    {
        w->loadCombinedLibs(combinedLibs);
    }

    static void hideTreeItem(MainWindow *w, QTreeWidget *tree, const QString &filter)
    {
        w->hideTreeItem(tree, filter);
    }

    static void hideListItem(MainWindow *w, QListWidget *list, const QString &filter)
    {
        w->hideListItem(list, filter);
    }

    static bool filterTreeItem(MainWindow *w, QTreeWidgetItem *item, const QString &filter)
    {
        return w->filterTreeItem(item, filter);
    }

    static AssistantMcp *assistantMcp(MainWindow *w)
    {
        return w->m_assistantMcp;
    }

    /*! Swaps the Room MCP client (nullptr keeps tests off the external Python server). */
    static RoomMcpClient *swapRoomMcp(MainWindow *w, RoomMcpClient *client)
    {
        RoomMcpClient *previous = w->m_roomMcp;
        w->m_roomMcp = client;
        return previous;
    }

    static QString messagesText(MainWindow *w)
    {
        return w->m_ui->textMessages->toPlainText();
    }

    static void continueHierarchyTree(MainWindow *w)
    {
        w->continueHierarchyTree();
    }

    static void clickLogAnchor(MainWindow *w, const QString &href)
    {
        w->onLogAnchorClicked(QUrl(href));
    }

    static QString firstHierarchyMoreAnchor(MainWindow *w)
    {
        const QTextDocument *doc = w->m_ui->textMessages->document();
        for (QTextBlock block = doc->begin(); block != doc->end(); block = block.next()) {
            for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                if (fragment.charFormat().isAnchor()
                    && fragment.charFormat().anchorHref() == QLatin1String("door-hierarchy:more")) {
                    return fragment.text();
                }
            }
        }
        return QString();
    }

    static QString resolveProjectPath(MainWindow *w, const QString &projectsFile, const QString &rawPath)
    {
        return w->resolveProjectPath(projectsFile, rawPath);
    }

    static bool resolveCellViewFromPath(MainWindow *w, const QString &filePath,
                                        QString *groupName, QString *viewName)
    {
        return w->resolveCellViewFromPath(filePath, groupName, viewName);
    }

    static QString resolveCellDirectory(MainWindow *w, const QString &libName,
                                        const QString &groupName)
    {
        return w->resolveCellDirectory(libName, groupName);
    }

    static QString getCurrentGroupPath(MainWindow *w,
                                       const QString &viewName,
                                       bool toBeCreated = false)
    {
        return w->getCurrentGroupPath(viewName, toBeCreated);
    }

    static QStringList getCurrentViews(MainWindow *w,
                                       const QString &libName,
                                       const QString &groupName)
    {
        return w->getCurrentViews(libName, groupName);
    }

    static void copySelectedGroup(MainWindow *w)
    {
        w->copySelectedGroup();
    }

    static bool lmSelect(MainWindow *w,
                         const QString &library,
                         const QString &cell,
                         const QString &view,
                         QString *errorOut)
    {
        return w->lmSelect(library, cell, view, errorOut);
    }

    static bool lmCopyCell(MainWindow *w, const QString &library, const QString &cell, QString *errorOut)
    {
        return w->lmCopyCell(library, cell, errorOut);
    }

    static bool executeLmCommand(MainWindow *w, const QJsonObject &cmd, QString *errorOut)
    {
        return w->executeLmCommand(cmd, errorOut);
    }

    static bool replaySessionLog(MainWindow *w, const QString &path, QString *errorOut)
    {
        return w->replaySessionLog(path, errorOut);
    }

    static void pasteSelectedData(MainWindow *w)
    {
        w->pasteSelectedData();
    }

    static void addViewToBeCopied(MainWindow *w, const QString &viewPath)
    {
        w->m_copyData.clear();
        w->addViewToBeCopied(viewPath);
    }

    static void addGroupToBeCopied(MainWindow *w,
                                   const QString &groupName,
                                   const QString &groupPath)
    {
        w->m_copyData.clear();
        w->addGroupToBeCopied(groupName, groupPath);
    }

    static void loadViews(MainWindow *w, const QString &libName, const QString &groupName)
    {
        w->loadViews(libName, groupName);
    }

    static void loadGroups(MainWindow *w, const QString &libName)
    {
        w->loadGroups(libName);
    }

    static void loadLibraries(MainWindow *w)
    {
        w->loadLibraries();
    }

    static QString resolveEmSetupModelPy(MainWindow *w, const QString &libName,
                                         const QString &groupName)
    {
        return w->resolveEmSetupModelPy(libName, groupName);
    }

    static bool emSetupPathsOverlap(MainWindow *w, const QString &a, const QString &b)
    {
        return w->emSetupPathsOverlap(a, b);
    }

    static bool replaceDirFromCopy(MainWindow *w,
                                   const QString &srcDir,
                                   const QString &destDir,
                                   QString *errorMsg = nullptr)
    {
        return w->replaceDirFromCopy(srcDir, destDir, errorMsg);
    }

    static bool copyEmSetupModelBundle(MainWindow *w,
                                       const QString &sourceModelPy,
                                       const QString &destVariantDir,
                                       QString *errorMsg = nullptr)
    {
        return w->copyEmSetupModelBundle(sourceModelPy, destVariantDir, errorMsg);
    }

    static bool installStagedDirectory(MainWindow *w,
                                       const QString &stagingDir,
                                       const QString &destDir,
                                       QString *errorMsg = nullptr)
    {
        return w->installStagedDirectory(stagingDir, destDir, errorMsg);
    }

    static QString resolvePreferredViewPath(MainWindow *w, const QString &libName,
                                            const QString &groupName,
                                            QString *viewNameOut = nullptr)
    {
        return w->resolvePreferredViewPath(libName, groupName, viewNameOut);
    }

    static void loadProjectFile(MainWindow *w, const QString &fileName)
    {
        w->loadProjectFile(fileName);
    }

    static void saveProjectFile(MainWindow *w, const QString &fileName)
    {
        w->saveProjectFile(fileName);
    }

    static bool saveProjectEntriesToFile(MainWindow *w, const QString &fileName,
                                         const QList<QPair<QString, QString>> &entries,
                                         bool keepMissingPaths = false)
    {
        return w->saveProjectEntriesToFile(fileName, entries, keepMissingPaths);
    }

    static QString toLibStringLiteral(MainWindow *w, const QString &value)
    {
        return w->toLibStringLiteral(value);
    }

    static QStringList discoverCellNamesFromDisk(MainWindow *w, const QString &libraryName)
    {
        return w->discoverCellNamesFromDisk(libraryName);
    }

    static QStringList discoverViewNamesFromDisk(MainWindow *w, const QString &libraryName,
                                                 const QString &cellName)
    {
        return w->discoverViewNamesFromDisk(libraryName, cellName);
    }

    static bool hasWildcardDefineForLibrary(MainWindow *w, const QString &libraryName)
    {
        return w->hasWildcardDefineForLibrary(libraryName);
    }

    static QString techAttachPropertyKey(MainWindow *w, const QString &libraryName)
    {
        return w->techAttachPropertyKey(libraryName);
    }

    static void setTechLibraryAttach(MainWindow *w, const QString &libraryName,
                                     const QString &techLibraryName)
    {
        w->setTechLibraryAttach(libraryName, techLibraryName);
    }

    static void addTechLibraryAttach(MainWindow *w, const QString &libraryName,
                                     const QString &techLibraryName)
    {
        w->addTechLibraryAttach(libraryName, techLibraryName);
    }

    static void clearTechLibraryAttach(MainWindow *w, const QString &libraryName)
    {
        w->clearTechLibraryAttach(libraryName);
    }

    static QString getTechLibraryAttach(MainWindow *w, const QString &libraryName)
    {
        return w->getTechLibraryAttach(libraryName);
    }

    static QStringList getTechLibraryAttachList(MainWindow *w, const QString &libraryName)
    {
        return w->getTechLibraryAttachList(libraryName);
    }

    static QList<QPair<QString, QString>> getTechLibraryAttaches(MainWindow *w)
    {
        return w->getTechLibraryAttaches();
    }

    static QStringList getDesignLibrariesUsingTech(MainWindow *w, const QString &techLibraryName)
    {
        return w->getDesignLibrariesUsingTech(techLibraryName);
    }

    static bool isSchematicLikeView(MainWindow *w, const QString &viewName)
    {
        return w->isSchematicLikeView(viewName);
    }

    static void launchSchematicTool(MainWindow *w, const QString &tool, const QString &viewPath)
    {
        w->launchSchematicTool(tool, viewPath);
    }

    static bool createNewFile(MainWindow *w, const QString &fileName)
    {
        return w->createNewFile(fileName);
    }

    static void clearLibraryViewProperties(MainWindow *w)
    {
        w->clearLibraryViewProperties();
    }

    static void clearAllTechLibraryAttaches(MainWindow *w)
    {
        w->clearAllTechLibraryAttaches();
    }

    static void applyViewTreeIcon(MainWindow *w, QTreeWidgetItem *viewItem, const QString &viewName)
    {
        w->applyViewTreeIcon(viewItem, viewName);
    }

    static bool directoryContainsConfiguredViews(MainWindow *w,
                                                 const QString &dirPath,
                                                 QStringList *foundViews = nullptr)
    {
        return w->directoryContainsConfiguredViews(dirPath, foundViews);
    }

    static QStringList getCurrentGroups(MainWindow *w, const QString &libName)
    {
        return w->getCurrentGroups(libName);
    }

    static QMap<QString, QString> getCurrentLibraries(MainWindow *w)
    {
        return w->getCurrentLibraries();
    }

    static bool renameLibraryInternal(MainWindow *w,
                                      const QString &oldName,
                                      const QString &newName,
                                      QString *errorOut = nullptr)
    {
        return w->renameLibraryInternal(oldName, newName, errorOut);
    }

    static QStringList collectSupportedViewSuffixes(MainWindow *w)
    {
        return w->collectSupportedViewSuffixes();
    }

    static bool registerLoadedPdk(MainWindow *w, const DoorPdkInfo &pdk, QString *errorOut = nullptr)
    {
        return w->registerLoadedPdk(pdk, errorOut);
    }

    static QString resolveTechLibraryCorePath(MainWindow *w, const QString &techLibraryName)
    {
        return w->resolveTechLibraryCorePath(techLibraryName);
    }

    static QStringList resolveTechLibraryCorePaths(MainWindow *w, const QString &techLibraryName)
    {
        return w->resolveTechLibraryCorePaths(techLibraryName);
    }

    static QStringList registeredLibraryNames(MainWindow *w)
    {
        return w->registeredLibraryNames();
    }

    static QList<QPair<QString, QString>> getCurrentProjectEntries(MainWindow *w)
    {
        return w->getCurrentProjectEntries();
    }

    static QTreeWidget *libraryTree(MainWindow *w)
    {
        return w->m_ui->treeLibs;
    }

    static QListWidget *cellList(MainWindow *w)
    {
        return w->m_ui->listGroups;
    }

    static QListWidget *fileList(MainWindow *w)
    {
        return w->m_ui->listFiles;
    }

    static void populateCombinedLibraryGroup(MainWindow *w, const QString &groupName)
    {
        w->populateCombinedLibraryGroup(groupName);
    }

    static void refreshShowFiles(MainWindow *w)
    {
        w->refreshShowFiles();
    }

    static QStringList listNonViewFiles(MainWindow *w, const QString &library, const QString &cell)
    {
        return w->listNonViewFiles(library, cell);
    }

    static void filterCells(MainWindow *w, const QString &filter)
    {
        w->m_ui->txtCellSearch->setText(filter);
        w->on_txtCellSearch_textEdited(filter);
    }

    static void selectLibrary(MainWindow *w, const QString &library)
    {
        QTreeWidgetItem *item = w->getTreeItemByName(library);
        if (!item) {
            return;
        }
        w->m_ui->treeLibs->setCurrentItem(item);
        w->populateLibraryBrowser(library);
    }

    static void selectCell(MainWindow *w, const QString &cell)
    {
        for (int i = 0; i < w->m_ui->listGroups->count(); ++i) {
            QListWidgetItem *item = w->m_ui->listGroups->item(i);
            if (!item) {
                continue;
            }
            const QString stored = item->data(Qt::UserRole).toString();
            if (item->text() == cell || stored == cell) {
                w->m_ui->listGroups->setCurrentItem(item);
                w->on_listGroups_itemClicked(item);
                return;
            }
        }
    }
};

#endif // MAINWINDOW_TEST_HOOKS_H
