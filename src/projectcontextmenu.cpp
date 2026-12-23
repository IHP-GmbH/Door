#include <QMenu>
#include <QFile>
#include <QDebug>
#include <QScreen>
#include <QDateTime>
#include <QFileInfo>
#include <QSettings>
#include <QMouseEvent>
#include <QTextStream>
#include <QFileDialog>
#include <QGuiApplication>
#include <QListWidgetItem>
#include <QCheckBox>
#include <QMessageBox>
#include <QSet>
#include <QInputDialog>
#include <QDir>

#if QT_VERSION >= 0x050000
#include <QScreen>
#endif

#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "property.h"
#include "sessionlog.h"

/*!******************************************************************************************************************
 * \brief Deletes a folder recursively without following directory symlinks (Door #36).
 *
 * A symlink/junction is removed as a link only — its target outside the tree is left intact.
 * \param dirName     Absolute or relative path of the folder (or link) to delete.
 *******************************************************************************************************************/
bool MainWindow::removeDir(const QString &dirName) const
{
    if(dirName.isEmpty()) {
        return true;
    }

    const QFileInfo rootInfo(dirName);
    // Broken links still report isSymLink(); treat them as removable links.
    if(rootInfo.isSymLink()) {
        return QFile::remove(rootInfo.absoluteFilePath());
    }
    if(!rootInfo.exists()) {
        return true;
    }
    if(!rootInfo.isDir()) {
        return QFile::remove(rootInfo.absoluteFilePath());
    }

    QDir dir(rootInfo.absoluteFilePath());
    const QFileInfoList entries = dir.entryInfoList(
        QDir::NoDotAndDotDot | QDir::System | QDir::Hidden | QDir::AllDirs | QDir::Files,
        QDir::DirsFirst);
    for(const QFileInfo &info : entries) {
        bool ok = false;
        if(info.isSymLink()) {
            // Do not recurse into linked directories (would wipe PDK / shared results).
            ok = QFile::remove(info.absoluteFilePath());
        } else if(info.isDir()) {
            ok = removeDir(info.absoluteFilePath());
        } else {
            ok = QFile::remove(info.absoluteFilePath());
        }
        if(!ok) {
            return false;
        }
    }

    return dir.rmdir(rootInfo.absoluteFilePath());
}

/*!*****************************************************************************************************************
 * \brief Copies folder recursevly.
 * \param sourceFolder     Name of the source folder.
 * \param destFolder       Name of the target folder.
 ******************************************************************************************************************/
void MainWindow::copyDir(const QString &sourceFolder, const QString &destFolder) const
{
    QDir sourceDir(sourceFolder);
    if(!sourceDir.exists())
        return;

    QDir destDir(destFolder);
    if(!destDir.exists()) {
        destDir.mkdir(destFolder);
    }

    QStringList files = sourceDir.entryList(QDir::Files);
    for(int i = 0; i< files.count(); i++) {
        QString srcName = sourceFolder + "/" + files[i];
        QString destName = destFolder + "/" + files[i];
        QFile::copy(srcName, destName);
    }

    files.clear();
    files = sourceDir.entryList(QDir::AllDirs | QDir::NoDotAndDotDot);
    for(int i = 0; i< files.count(); i++) {
        QString srcName = sourceFolder + "/" + files[i];
        QString destName = destFolder + "/" + files[i];
        copyDir(srcName, destName);
    }
}

/*!*****************************************************************************************************************
 * \brief Displays a dialog box to confirm user action. For ex., removing folder or file.
 * \param title     Title to be display for user with action description.
 ******************************************************************************************************************/
bool MainWindow::askUserForAction(const QString &title) const
{
    QMessageBox msgBox;
    msgBox.setText(title);
    msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    msgBox.setDefaultButton(QMessageBox::No);

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QScreen* pScreen = QGuiApplication::screenAt(this->mapToGlobal(QPoint(this->width() / 2, 0)));
    QRect screenRect = pScreen ? pScreen->availableGeometry() : QRect();
#elif QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
    QScreen* pScreen = QGuiApplication::screenAt(this->mapToGlobal(QPoint(this->width() / 2, 0)));
    QRect screenRect = pScreen ? pScreen->availableGeometry() : QRect();
#elif QT_VERSION >= QT_VERSION_CHECK(5, 0, 0)
    QDesktopWidget desktop;
    QRect screenRect = desktop.screenGeometry(this);
#else
    QRect screenRect = QDesktopWidget().screen()->rect();
#endif


    msgBox.move(QPoint(screenRect.width()/2, screenRect.height()/2));

    int ret = msgBox.exec();

    switch (ret) {
        case QMessageBox::Yes:
            return(true);
            break;
        case QMessageBox::No:
            return(false);
            break;
        default:
            break;
    }

    return(false);
}
/*!******************************************************************************************************************
 * \brief Displays a dialog box to confirm file replacement.
 *******************************************************************************************************************/
bool MainWindow::askForFileReplacement() const
{
    return(askUserForAction("File already exists. Would you like to replace it?"));
}

/*!*******************************************************************************************************************
 * \brief Displays delete confirmation with optional permanent removal from disk.
 * \param permanent  Set to true when the user checks "Permanent".
 * \return True if the user confirmed, false on Cancel.
 ********************************************************************************************************************/
bool MainWindow::promptDeleteChoice(bool *permanent, const QString &detail) const
{
    QMessageBox msgBox;
    msgBox.setWindowTitle(tr("Delete"));
    msgBox.setText(tr("Remove selected item(s) from the project?"));
    QString info = tr("Without Permanent, entries are removed from the project file only.");
    if(!detail.trimmed().isEmpty()) {
        info = detail.trimmed() + QStringLiteral("\n\n") + info;
    }
    msgBox.setInformativeText(info);
    msgBox.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
    msgBox.setDefaultButton(QMessageBox::Cancel);

    QCheckBox *permanentCheck = new QCheckBox(tr("Permanent (delete from disk)"));
    permanentCheck->setChecked(false);
    msgBox.setCheckBox(permanentCheck);

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QScreen *pScreen = QGuiApplication::screenAt(this->mapToGlobal(QPoint(this->width() / 2, 0)));
    QRect screenRect = pScreen ? pScreen->availableGeometry() : QRect();
#elif QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
    QScreen *pScreen = QGuiApplication::screenAt(this->mapToGlobal(QPoint(this->width() / 2, 0)));
    QRect screenRect = pScreen ? pScreen->availableGeometry() : QRect();
#elif QT_VERSION >= QT_VERSION_CHECK(5, 0, 0)
    QDesktopWidget desktop;
    QRect screenRect = desktop.screenGeometry(this);
#else
    QRect screenRect = QDesktopWidget().screen()->rect();
#endif

    msgBox.move(QPoint(screenRect.width() / 2, screenRect.height() / 2));

    if(msgBox.exec() != QMessageBox::Ok) {
        return false;
    }

    if(permanent) {
        *permanent = permanentCheck->isChecked();
    }

    return true;
}

/*!*******************************************************************************************************************
 * \brief Displays a dialog box to confirm permanent removing of file.
 ********************************************************************************************************************/
bool MainWindow::askForPermanentDelete() const
{
    bool permanent = false;
    if(!promptDeleteChoice(&permanent)) {
        return false;
    }

    return permanent;
}

/*!*******************************************************************************************************************
 * \brief Creates and displays menu for project group (nested projects).
 ********************************************************************************************************************/
void MainWindow::createProjectUnionMenu()
{
    QMenu *menu = new QMenu(this);

    QAction *proj = new QAction(tr("&Remove"), this);
    proj->setStatusTip(tr("Remove group"));
    connect(proj, SIGNAL(triggered()), this, SLOT(removeGroupUnion()));
    menu->addAction(proj);

    QMenu *menuGroup = menu->addMenu("Add To Group");

    QString curProjName = getCurrentUnionName();
    if(curProjName.isEmpty()) {
        return;
    }

    for(int i = 0; i < m_ui->treeLibs->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_ui->treeLibs->topLevelItem(i);
        if(!item) {
            continue;
        }

        if(item->childCount()) {
            continue;
        }

        QString projName = item->text(0);
        if(projName.isEmpty()) {
            continue;
        }

        if(projName == curProjName) {
            continue;
        }

        QAction *projId = new QAction(projName, this);
        projId->setStatusTip(projName);
        connect(projId, SIGNAL(triggered()), this, SLOT(mergeProjectIntoGroup()));
        menuGroup->addAction(projId);
    }

    menu->addMenu(menuGroup);

    menu->popup(QCursor::pos());
    menu->exec();

    delete menu;
}

/*!******************************************************************************************************************
 * \brief Creates and displays menu for project (library) tree widget. It is used for projects management.
 * \param pos       Point(x, y) where to display menu.
 *******************************************************************************************************************/
void MainWindow::showLibraryMenu(const QPoint &pos)
{
    // Decide from the click position — currentItem can still be a PDK after
    // clicking empty background, which previously hid "Add New..." entirely.
    QTreeWidgetItem *clickedItem = m_ui->treeLibs->itemAt(pos);
    QTreeWidgetItem *currentItem = clickedItem;

    if(!clickedItem) {
        // Empty area: drop stale PDK/library selection so the project menu shows.
        m_ui->treeLibs->clearSelection();
        m_ui->treeLibs->setCurrentItem(nullptr);
        clearLibrarySelectionDependentViews();
    } else if(clickedItem->data(0, RoleType).toInt() == ItemPdkRoot) {
        QMenu *menu = new QMenu(this);

        QAction *addLib = new QAction(tr("&Add New..."), this);
        addLib->setIcon(QIcon(":/icons/category.svg"));
        addLib->setStatusTip(tr("Add a library directory, or a PDK if .door-pdk.json / Open-PDK layout is present."));
        connect(addLib, &QAction::triggered, this, &MainWindow::addNewProject);
        menu->addAction(addLib);
        menu->addSeparator();

        QAction *infoAct = new QAction(tr("&Info"), this);
        connect(infoAct, &QAction::triggered, this, [this, currentItem]() {
            const QString path = currentItem->data(0, RolePdkPath).toString();
            const QString pdkName = currentItem->text(0);
            QString extra = QStringLiteral("\tType: Technology PDK\n");
            for (const DoorPdkInfo &pdk : m_loadedPdks) {
                if (pdk.name != pdkName) {
                    continue;
                }
                extra += QStringLiteral("\tDescriptor: ")
                    + (pdk.descriptorPath.isEmpty() ? QStringLiteral("(auto-detect)")
                                                    : pdk.descriptorPath)
                    + QLatin1Char('\n');
                extra += QStringLiteral("\tlibs.tech layers: ") + pdk.tech.layers + QLatin1Char('\n');
                extra += QStringLiteral("\tlibs.tech DRC: ") + pdk.tech.drc + QLatin1Char('\n');
                extra += QStringLiteral("\tlibs.tech LVS: ") + pdk.tech.lvs + QLatin1Char('\n');
                extra += QStringLiteral("\tLock: ")
                    + (doorPdkIsLocked(m_currentProjFile, pdkName)
                           ? QStringLiteral("locked")
                           : QStringLiteral("unlocked"))
                    + QLatin1Char('\n');
                break;
            }
            showFolderInfo(QStringLiteral("PDK"), pdkName,
                           path.isEmpty() ? getLibraryPath(pdkName) : path,
                           true, extra);
        });
        menu->addAction(infoAct);

        QAction *descAct = new QAction(tr("Edit &Descriptor…"), this);
        descAct->setStatusTip(tr("Open .door-pdk.json (JSON editor + resolved path tree)."));
        connect(descAct, &QAction::triggered, this, [this, currentItem]() {
            const QString pdkName = currentItem->text(0);
            const QString path = currentItem->data(0, RolePdkPath).toString();
            editPdkDescriptor(pdkName, path);
        });
        menu->addAction(descAct);

        const QString pdkNameForLock = currentItem->text(0);
        const bool pdkLocked = doorPdkIsLocked(m_currentProjFile, pdkNameForLock);
        QAction *lockAct = new QAction(pdkLocked ? tr("&Unlock PDK…") : tr("&Lock PDK"), this);
        lockAct->setStatusTip(pdkLocked
                                  ? tr("Allow writes to PDK symbols. Overwriting is at your own responsibility.")
                                  : tr("Protect PDK symbols from overwrite."));
        connect(lockAct, &QAction::triggered, this, [this, pdkNameForLock]() {
            togglePdkLock(pdkNameForLock);
        });
        menu->addAction(lockAct);

        QAction *removeAct = new QAction(tr("&Remove PDK"), this);
        connect(removeAct, &QAction::triggered, this, [this, currentItem]() {
            const QString pdkName = currentItem->text(0);
            for (int i = 0; i < m_loadedPdks.size(); ++i) {
                if (m_loadedPdks.at(i).name != pdkName) {
                    continue;
                }
                for (const DoorPdkLibrary &lib : m_loadedPdks.at(i).libraries) {
                    removeLibraryPropertyKeys(lib.name);
                }
                m_loadedPdks.removeAt(i);
                break;
            }
            loadLibraries();
            applyPdkTreeGrouping();
            setStateChanged();
            if (!m_currentProjFile.isEmpty()) {
                saveProjectFile(m_currentProjFile);
            }
        });
        menu->addAction(removeAct);
        menu->exec(m_ui->treeLibs->mapToGlobal(pos));
        delete menu;
        return;
    } else if(clickedItem->childCount()) {
        createProjectUnionMenu();
        return;
    }

    if(clickedItem) {
        QMouseEvent event(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        mousePressEvent(&event);
        currentItem = m_ui->treeLibs->currentItem();
    }

    QMenu *menu = new QMenu(this);

    QAction *proj = new QAction(tr("&Add New..."), this);
    proj->setIcon(QIcon(":/icons/category.svg"));
    proj->setStatusTip(tr("Add a library directory, or a PDK if .door-pdk.json / Open-PDK layout is present."));
    connect(proj, &QAction::triggered, this, &MainWindow::addNewProject);
    menu->addAction(proj);

    QList<QTreeWidgetItem *> items = m_ui->treeLibs->selectedItems();
    if(items.count()) {
        QAction *addExisting = new QAction(tr("Add &Existing Cell..."), this);
        addExisting->setIcon(QIcon(":/icons/view.svg"));
        addExisting->setStatusTip(tr("Add existing supported cell view."));
        connect(addExisting, &QAction::triggered, this, &MainWindow::addExistingCell);
        menu->addAction(addExisting);
    }

    QAction *addExistingLib = new QAction(tr("Add Existing &Library..."), this);
    addExistingLib->setIcon(QIcon(":/icons/category.svg"));
    addExistingLib->setStatusTip(tr(
        "Add an existing library folder that already contains configured view files "
        "(Tool Manager suffixes; emsetup is a folder)."));
    connect(addExistingLib, &QAction::triggered, this, &MainWindow::addExistingLibrary);
    menu->addAction(addExistingLib);

    if(items.count()) {
        menu->addSeparator();

        QAction *copyProj = new QAction(tr("&Copy"), this);
        copyProj->setIcon(QIcon(":/icons/copy.svg"));
        copyProj->setShortcut(QKeySequence::Copy);
        copyProj->setStatusTip(tr("Copy project."));
        copyProj->setShortcutContext(Qt::WidgetShortcut);
        connect(copyProj, &QAction::triggered, this, &MainWindow::copySelectedProject);
        menu->addAction(copyProj);
        addAction(copyProj);

        if(isProjectCopied()) {
            QAction *pasteProj = new QAction(tr("&Paste"), this);
            pasteProj->setIcon(QIcon(":/icons/paste.svg"));
            pasteProj->setShortcut(QKeySequence::Paste);
            pasteProj->setStatusTip(tr("Paste project."));
            pasteProj->setShortcutContext(Qt::WidgetShortcut);
            connect(pasteProj, &QAction::triggered, this, &MainWindow::pasteSelectedData);
            menu->addAction(pasteProj);
            addAction(pasteProj);
        }

        const QSet<QString> pdkMembers = pdkMemberLibraryNames();
        bool selectionIncludesPdkLib = false;
        for(QTreeWidgetItem *sel : items) {
            if(sel && pdkMembers.contains(sel->text(0).trimmed())) {
                selectionIncludesPdkLib = true;
                break;
            }
        }

        if(!selectionIncludesPdkLib) {
            QAction *delProj = new QAction(tr("&Delete"), this);
            delProj->setIcon(QIcon(":/icons/delete.svg"));
            delProj->setShortcut(QKeySequence::Delete);
            delProj->setStatusTip(tr("Delete project."));
            delProj->setShortcutContext(Qt::WidgetShortcut);
            connect(delProj, &QAction::triggered, this, &MainWindow::removeSelectedProject);
            menu->addAction(delProj);
            addAction(delProj);
        }

        QAction *projInfo = new QAction(tr("&Info"), this);
        projInfo->setIcon(QIcon(":/icons/info.svg"));
        projInfo->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
        projInfo->setStatusTip(tr("Show project information."));
        projInfo->setShortcutContext(Qt::WidgetShortcut);
        connect(projInfo, &QAction::triggered, this, &MainWindow::showProjectInfo);
        menu->addAction(projInfo);
        addAction(projInfo);

        if(!selectionIncludesPdkLib) {
            QAction *renameLib = new QAction(tr("&Rename"), this);
            renameLib->setIcon(style()->standardIcon(QStyle::SP_FileDialogContentsView));
            renameLib->setShortcut(QKeySequence(Qt::Key_F2));
            renameLib->setStatusTip(tr("Rename selected library."));
            renameLib->setShortcutContext(Qt::WidgetShortcut);
            connect(renameLib, &QAction::triggered, this, &MainWindow::renameSelectedLibrary);
            menu->addAction(renameLib);
            addAction(renameLib);
        } else {
            QAction *pdkLocked = new QAction(
                tr("Delete/Rename disabled (PDK library)"), this);
            pdkLocked->setEnabled(false);
            menu->addAction(pdkLocked);
        }

        menu->addSeparator();

        const QStringList attachedTechs = getTechLibraryAttachList(getCurrentLibraryName());
        if(!attachedTechs.isEmpty()) {
            QAction *techInfo = new QAction(
                tr("Tech libraries: %1").arg(attachedTechs.join(QStringLiteral(", "))), this);
            techInfo->setEnabled(false);
            menu->addAction(techInfo);
        }

        QAction *attachTech = new QAction(tr("Attach Tech Library..."), this);
        attachTech->setStatusTip(tr("Add a tech/primitive ROOM library for schematic tools (PDK, analogLib, commonLib, …)."));
        connect(attachTech, &QAction::triggered, this, &MainWindow::attachTechLibrary);
        menu->addAction(attachTech);

        if(!attachedTechs.isEmpty()) {
            QAction *detachTech = new QAction(tr("Detach Tech Library..."), this);
            connect(detachTech, &QAction::triggered, this, &MainWindow::detachTechLibrary);
            menu->addAction(detachTech);
        }

        QMap<QString, QString> projects = getCurrentLibraries();
        if(projects.count() && currentItem && !currentItem->parent()) {
            QMenu *menuGroup = menu->addMenu(tr("Group with"));
            menuGroup->setIcon(QIcon(":/icons/category.svg"));

            const QString curProjName = getCurrentLibraryName();
            if(curProjName.isEmpty()) {
                delete menu;
                return;
            }

            QMap<QString, QString>::const_iterator it;
            for(it = projects.constBegin(); it != projects.constEnd(); ++it) {
                const QString projName = it.key();

                if(projName.isEmpty()) {
                    continue;
                }

                if(projName == curProjName) {
                    continue;
                }

                QTreeWidgetItem *item = getTreeItemByName(projName);
                if(item && item->parent()) {
                    continue;
                }

                QAction *projId = new QAction(projName, this);
                projId->setIcon(QIcon(":/icons/category.svg"));
                projId->setStatusTip(projName);
                connect(projId, &QAction::triggered, this, &MainWindow::mergeProjectIntoGroup);
                menuGroup->addAction(projId);
            }
        }
        else if(currentItem && currentItem->parent()) {
            QAction *ungroupInfo = new QAction(tr("&Ungroup"), this);
            ungroupInfo->setIcon(QIcon(":/icons/delete.svg"));
            ungroupInfo->setStatusTip(tr("Remove project from group."));
            connect(ungroupInfo, &QAction::triggered, this, &MainWindow::removeFromGroup);
            menu->addAction(ungroupInfo);
        }
    }

    menu->addSeparator();

    QMenu *gitMenu = menu->addMenu(tr("Git"));
    gitMenu->setIcon(QIcon(":/icons/git_branch.svg"));

    QAction *gitStatus = new QAction(tr("Status"), this);
    gitStatus->setIcon(QIcon(":/icons/git_status.svg"));
    gitStatus->setStatusTip(tr("Show git status."));
    connect(gitStatus, &QAction::triggered, this, &MainWindow::gitShowStatus);
    gitMenu->addAction(gitStatus);

    QAction *gitCommit = new QAction(tr("Commit"), this);
    gitCommit->setIcon(QIcon(":/icons/git_commit.svg"));
    gitCommit->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    gitCommit->setStatusTip(tr("Commit changes."));
    gitCommit->setShortcutContext(Qt::WidgetShortcut);
    connect(gitCommit, &QAction::triggered, this, &MainWindow::gitCommitChanges);
    gitMenu->addAction(gitCommit);
    addAction(gitCommit);

    QAction *gitLog = new QAction(tr("Log"), this);
    gitLog->setIcon(style()->standardIcon(QStyle::SP_FileDialogDetailedView));
    gitLog->setStatusTip(tr("Show git log."));
    connect(gitLog, &QAction::triggered, this, &MainWindow::gitShowLog);
    gitMenu->addAction(gitLog);

    QAction *gitDiff = new QAction(tr("Diff"), this);
    gitDiff->setIcon(style()->standardIcon(QStyle::SP_FileDialogContentsView));
    gitDiff->setStatusTip(tr("Show git diff."));
    connect(gitDiff, &QAction::triggered, this, &MainWindow::gitShowDiff);
    gitMenu->addAction(gitDiff);

    QAction *gitPull = new QAction(tr("Pull"), this);
    gitPull->setIcon(QIcon(":/icons/git_pull.svg"));
    gitPull->setStatusTip(tr("Pull changes from remote repository."));
    connect(gitPull, &QAction::triggered, this, &MainWindow::gitPull);
    gitMenu->addAction(gitPull);

    QAction *gitPush = new QAction(tr("Push"), this);
    gitPush->setIcon(QIcon(":/icons/git_push.svg"));
    gitPush->setStatusTip(tr("Push changes to remote repository."));
    connect(gitPush, &QAction::triggered, this, &MainWindow::gitPush);
    gitMenu->addAction(gitPush);

    QAction *gitCheckout = new QAction(tr("Checkout..."), this);
    gitCheckout->setIcon(QIcon(":/icons/git_branch.svg"));
    gitCheckout->setStatusTip(tr("Checkout branch."));
    connect(gitCheckout, &QAction::triggered, this, &MainWindow::gitCheckout);
    gitMenu->addAction(gitCheckout);

    menu->exec(QCursor::pos());

    delete menu;
}

/*!******************************************************************************************************************
 * \brief Copies selected project to the buffer.
 *******************************************************************************************************************/
void MainWindow::copySelectedProject()
{
    QList<QTreeWidgetItem *> items = m_ui->treeLibs->selectedItems();
    if(!items.count()) {
        return;
    }

    clearCurrentCopyState();

    foreach(QTreeWidgetItem *item, items) {
        if(!item->text(0).isEmpty()) {
            addProjectToBeCopied(item->text(0));
            logLmCommand(QStringLiteral("copy_library(%1)")
                             .arg(SessionLog::pyQuote(item->text(0))));
        }
    }
}

/*!******************************************************************************************************************
 * \brief Pastes selected data (could be project, group or file.
 *******************************************************************************************************************/
void MainWindow::pasteSelectedData()
{
    if(!m_copyData.count()) {
        return;
    }

    if(m_currentCopyState == NONE) {
        return;
    }

    if(isProjectCopied()) {
        foreach(const QString &projName, m_copyData) {
            QString key = getLibraryKeyPrefix() + projName;
            QString projPath = m_properties->get<QString>(key);

            if(QFileInfo(projPath).isDir()) {
                QString targetName = generateCopyName(projName, QFileInfo(projPath).absolutePath());

                QString libName = QFileInfo(targetName).completeBaseName();
                logLmCommand(QStringLiteral("paste_library(%1, %2)")
                                 .arg(SessionLog::pyQuote(projName), SessionLog::pyQuote(libName)));
                info(QString("Coping '%1'' to '%2'...").arg(projName).arg(libName), false);

                copyDir(projPath, targetName);

                QTreeWidgetItem *item = new QTreeWidgetItem;
                item->setText(0, libName);
                item->setFlags(item->flags() | Qt::ItemIsEditable);
                m_ui->treeLibs->addTopLevelItem(item);

                key = getLibraryKeyPrefix() + libName;
                m_properties->set(key, targetName);

                setStateChanged();
            }
        }
    }
    else if(isGroupCopied()) {
        // Door #40: cells live in <library>/<cell>/… (not <library>/<view>/<cell>.<view>).
        if(m_copyData.count() != 2) {
            error(tr("Copy buffer does not contain a cell."), false);
            m_copyData.clear();
            m_currentCopyState = NONE;
            return;
        }

        const QString groupName = m_copyData[0];
        const QString srcCellDir = m_copyData[1];
        if(!QFileInfo(srcCellDir).isDir()) {
            error(tr("Copied cell folder no longer exists:\n%1").arg(srcCellDir), false);
            m_copyData.clear();
            m_currentCopyState = NONE;
            return;
        }

        const QString tarLibName = getCurrentLibraryName();
        const QString tarLibPath = getCurrentLibraryPath();
        if(refuseIfPdkLibraryLocked(tarLibName)) {
            m_copyData.clear();
            m_currentCopyState = NONE;
            return;
        }
        if(tarLibName.isEmpty() || !QFileInfo(tarLibPath).isDir()) {
            error(tr("Select a directory library as the paste target."), false);
            m_copyData.clear();
            m_currentCopyState = NONE;
            return;
        }

        const QString destCellDir =
            QDir::toNativeSeparators(QDir(tarLibPath).filePath(groupName));
        if(emSetupPathsOverlap(srcCellDir, destCellDir)) {
            error(tr("Source and destination cell folders overlap. Nothing was changed:\n%1")
                      .arg(destCellDir),
                  false);
            m_copyData.clear();
            m_currentCopyState = NONE;
            return;
        }

        if(QDir(destCellDir).exists()) {
            if(!askForFileReplacement()) {
                m_copyData.clear();
                m_currentCopyState = NONE;
                return;
            }
            QString copyErr;
            if(!replaceDirFromCopy(srcCellDir, destCellDir, &copyErr)) {
                error(copyErr.isEmpty()
                          ? tr("Failed to paste cell into:\n%1").arg(destCellDir)
                          : copyErr,
                      false);
                m_copyData.clear();
                m_currentCopyState = NONE;
                return;
            }
        } else {
            copyDir(srcCellDir, destCellDir);
            if(!QDir(destCellDir).exists()) {
                error(tr("Failed to paste cell into:\n%1").arg(destCellDir), false);
                m_copyData.clear();
                m_currentCopyState = NONE;
                return;
            }
        }

        logLmCommand(QStringLiteral("paste_cell(%1, %2)")
                         .arg(SessionLog::pyQuote(groupName), SessionLog::pyQuote(tarLibName)));
        info(tr("Pasted cell '%1' into library '%2'.").arg(groupName, tarLibName), false);
        loadGroups(tarLibName);
        for(int i = 0; i < m_ui->listGroups->count(); ++i) {
            QListWidgetItem *item = m_ui->listGroups->item(i);
            if(item && item->text() == groupName) {
                m_ui->listGroups->setCurrentItem(item);
                loadViews(tarLibName, groupName);
                break;
            }
        }
        setStateChanged();
    }
    else if(isViewCopied()) {
        const QString tarLibName = getCurrentLibraryName();
        const QString tarGroupName = getCurrentGroupName();
        if(refuseIfPdkLibraryLocked(tarLibName)) {
            m_copyData.clear();
            m_currentCopyState = NONE;
            return;
        }
        if(tarLibName.isEmpty() || tarGroupName.isEmpty()) {
            error(tr("Select a target cell before pasting a view."), false);
            m_copyData.clear();
            m_currentCopyState = NONE;
            return;
        }

        const QString cellDir = getCurrentGroupPath(QString(), true);
        if(!QFileInfo(cellDir).isDir()) {
            error(tr("Cannot resolve target cell folder for '%1/%2'.")
                      .arg(tarLibName, tarGroupName),
                  false);
            m_copyData.clear();
            m_currentCopyState = NONE;
            return;
        }

        int pasted = 0;
        foreach(const QString &viewPath, m_copyData) {
            const QFileInfo srcFi(viewPath);
            if(!srcFi.exists()) {
                error(tr("Copied view no longer exists:\n%1").arg(viewPath), false);
                continue;
            }

            QString srcGroup;
            QString srcView;
            resolveCellViewFromPath(viewPath, &srcGroup, &srcView);
            if(srcGroup.isEmpty()) {
                srcGroup = srcFi.completeBaseName();
            }

            QString destPath;
            if(srcFi.isDir() || isEmSetupViewName(srcView)) {
                destPath = emSetupDirPath(cellDir, tarGroupName);
            } else if(viewPath.endsWith(QStringLiteral(".room"), Qt::CaseInsensitive)
                      && !srcView.isEmpty()) {
                destPath = QDir::toNativeSeparators(
                    roomViewFilePath(cellDir, tarGroupName, srcView));
            } else {
                // Keep the native suffix (sch/sym/gds/…); rename cell prefix to target.
                QString destName = srcFi.fileName();
                if(!srcGroup.isEmpty()
                   && destName.startsWith(srcGroup + QLatin1Char('.'), Qt::CaseInsensitive)) {
                    destName = tarGroupName + destName.mid(srcGroup.size());
                } else {
                    const QString suffix = srcFi.completeSuffix();
                    destName = tarGroupName
                        + (suffix.isEmpty() ? QString()
                                            : (QLatin1Char('.') + suffix));
                }
                destPath = QDir::toNativeSeparators(QDir(cellDir).filePath(destName));
            }

            if(emSetupPathsOverlap(viewPath, destPath)) {
                error(tr("Source and destination overlap. Nothing was changed:\n%1")
                          .arg(destPath),
                      false);
                continue;
            }

            if(srcFi.isDir()) {
                if(QDir(destPath).exists()) {
                    if(!askForFileReplacement()) {
                        continue;
                    }
                    QString copyErr;
                    if(!replaceDirFromCopy(viewPath, destPath, &copyErr)) {
                        error(copyErr.isEmpty()
                                  ? tr("Failed to paste view into:\n%1").arg(destPath)
                                  : copyErr,
                              false);
                        continue;
                    }
                } else {
                    copyDir(viewPath, destPath);
                    if(!QDir(destPath).exists()) {
                        error(tr("Failed to paste view into:\n%1").arg(destPath), false);
                        continue;
                    }
                }
            } else {
                if(QFileInfo::exists(destPath)) {
                    if(!askForFileReplacement()) {
                        continue;
                    }
                    QFile::remove(destPath);
                }
                if(!QFile::copy(viewPath, destPath) || !QFileInfo::exists(destPath)) {
                    error(tr("Failed to paste view '%1' to '%2'")
                              .arg(viewPath, destPath),
                          false);
                    continue;
                }
            }

            logLmCommand(QStringLiteral("paste_view(%1, %2, %3)")
                             .arg(SessionLog::pyQuote(tarLibName),
                                  SessionLog::pyQuote(tarGroupName),
                                  SessionLog::pyQuote(destPath)));
            info(tr("Pasted view '%1' to '%2'").arg(viewPath, destPath), false);
            ++pasted;
            setStateChanged();
        }

        if(pasted == 0) {
            error(tr("Nothing was pasted."), false);
        } else {
            loadViews(tarLibName, tarGroupName);
        }
    }

    m_copyData.clear();
    m_currentCopyState = NONE;
}

/*!*****************************************************************************************************************
 * \brief Creates new project (library) and adds it to the tree widget.
 ******************************************************************************************************************/
void MainWindow::addNewProject()
{
    QString workDir = getCurrentWorkingDir();
    QString projName = QFileDialog::getExistingDirectory(this,
                                                         tr("Choose or create a new project directory."),
                                                         workDir);

    if (projName.isEmpty()) {
        return;
    }

    // PDK if .door-pdk.json exists (or classic Open-PDK libs.ref + libs.tech layout).
    if (tryAddDirectoryAsPdk(projName)) {
#if QT_VERSION >= 0x050000
        m_ui->treeLibs->sortByColumn(0, Qt::AscendingOrder);
#else
        m_ui->treeLibs->sortByColumn(0);
#endif
        return;
    }

    QString libName = QFileInfo(projName).completeBaseName();

    bool addProj = true;
    for (int i = 0; i < m_ui->treeLibs->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_ui->treeLibs->topLevelItem(i);
        if (item && item->text(0) == libName) {
            addProj = false;
            break;
        }
    }

    if (addProj) {
        QTreeWidgetItem *item = new QTreeWidgetItem;
        item->setText(0, libName);
        m_ui->treeLibs->addTopLevelItem(item);

        setLibraryRootDirectory(libName, projName);

        m_ui->treeLibs->setCurrentItem(item);
        on_treeLibs_itemClicked(item, 0);

        if (!m_currentProjFile.isEmpty()) {
            saveProjectFile(m_currentProjFile);
        } else {
            setStateChanged();
        }
    }

#if QT_VERSION >= 0x050000
    m_ui->treeLibs->sortByColumn(0, Qt::AscendingOrder);
#else
    m_ui->treeLibs->sortByColumn(0);
#endif
}

/*!******************************************************************************************************************
 * \brief Removes selected project (library).
 *******************************************************************************************************************/
void MainWindow::removeSelectedProject()
{
    QList<QTreeWidgetItem *> items = m_ui->treeLibs->selectedItems();
    if(!items.count()) {
        return;
    }

    const QSet<QString> pdkMembers = pdkMemberLibraryNames();
    QSet<QString> libNames;
    QStringList pathPreview;
    for(QTreeWidgetItem *item : items) {
        if(!item || item->childCount()) {
            continue;
        }

        const QString libName = item->text(0).trimmed();
        if(libName.isEmpty()) {
            continue;
        }
        if(pdkMembers.contains(libName)) {
            error(tr("Refusing to delete PDK library '%1' (would modify the PDK on disk).")
                     .arg(libName),
                 false);
            continue;
        }
        libNames.insert(libName);
        const QString libPath = getLibraryPath(libName);
        if(!libPath.isEmpty()) {
            pathPreview << libPath;
        }
    }

    if(libNames.isEmpty()) {
        return;
    }

    bool deleteProject = false;
    const QString detail = pathPreview.isEmpty()
            ? QString()
            : tr("On-disk path(s):\n%1").arg(pathPreview.join(QLatin1Char('\n')));
    if(!promptDeleteChoice(&deleteProject, detail)) {
        return;
    }

    bool changed = false;
    for(const QString &libName : libNames) {
        const QString libPath = getLibraryPath(libName);
        logLmCommand(QStringLiteral("delete_library(%1)")
                         .arg(SessionLog::pyQuote(libName)));

        for(int j = 0; j < m_ui->treeLibs->topLevelItemCount(); ++j) {
            QTreeWidgetItem *item = m_ui->treeLibs->topLevelItem(j);
            if(!item) {
                continue;
            }

            if(item->text(0) == libName && !item->childCount()) {
                delete m_ui->treeLibs->takeTopLevelItem(j);
                break;
            }

            if(item->childCount()) {
                for(int k = 0; k < item->childCount(); ++k) {
                    QTreeWidgetItem *child = item->child(k);
                    if(child && child->text(0) == libName) {
                        delete item->takeChild(k);
                        break;
                    }
                }
            }
        }

        removeLibraryPropertyKeys(libName);

        if(deleteProject && !libPath.isEmpty()) {
            info(QString("Removing library '%1'").arg(libPath), false);
            if(!removeDir(libPath)) {
                error(tr("Failed to remove library folder:\n%1").arg(libPath), false);
            }
        }

        changed = true;
    }

    if(changed) {
        setStateChanged();
        if(!m_currentProjFile.isEmpty()) {
            saveProjectFile(m_currentProjFile);
        }
    }

#if QT_VERSION >= 0x050000
    m_ui->treeLibs->sortByColumn(0, Qt::AscendingOrder);
#else
    m_ui->treeLibs->sortByColumn(0);
#endif
}

/*!*********************************************************************************************************************
 * \brief Prints folder Unix information into the MainWindow output window.
 * \param title       Title to print (for ex., Library, Cell, Category, View).
 * \param alias       If file is aliased then it prints the real (aliased) name.
 * \param folderPath  Path to the folder which is requested for printing its information.
 * \param clear       Clears MainWindow output window before printing message.
 **********************************************************************************************************************/
void MainWindow::showFolderInfo(const QString &title, const QString &alias, const QString &folderPath, bool clear, const QString &extraLines)
{
    if(!QFileInfo(folderPath).exists()) {
        return;
    }

    QString owner = QFileInfo(folderPath).owner();
    QString group = QFileInfo(folderPath).group();
    // Qt: MM = month, mm = minutes (was wrongly showing e.g. 14:56:2026).
    QString lastModify = QFileInfo(folderPath).lastModified().toString(QStringLiteral("dd.MM.yyyy"));

    QString permissions = "";
    if(QFileInfo(folderPath).isReadable()) {
        permissions += "r";
    }
    else {
        permissions += "-";
    }

    if(QFileInfo(folderPath).isWritable()) {
        permissions += "w";
    }
    else {
        permissions += "-";
    }

    if(QFileInfo(folderPath).isExecutable()) {
        permissions += "x";
    }
    else {
        permissions += "-";
    }

    QString msg = title + ": \n";
    msg += "\tName: " + alias + "\n";
    // Forward slashes: the line is copied into Python strings on Windows.
    msg += "\tRead Path: " + QDir::fromNativeSeparators(folderPath) + "\n";
    msg += "\tOwner: " + owner + "\n";
    msg += "\tGroup: " + group + "\n";
    msg += "\tLast Modify: " + lastModify + "\n";
    msg += "\tPermissions: " + permissions + "\n";
    if(!extraLines.isEmpty()) {
        msg += QString(extraLines).replace(QLatin1Char('\\'), QLatin1Char('/'));
    }

    info(msg, clear);
}

/*!*********************************************************************************************************************
 * \brief Prints library folder Unix information into the MainWindow output window.
 **********************************************************************************************************************/
void MainWindow::showProjectInfo()
{
    QList<QTreeWidgetItem *> items = m_ui->treeLibs->selectedItems();
    if(!items.count()) {
        return;
    }

    QTreeWidgetItem *projId = items.first();
    QString projName = projId->text(0);
    if(projName.isEmpty()) {
        return;
    }

    QString libPath = getLibraryPath(projName);
    if(!QFileInfo(libPath).isDir()) {
        return;
    }

    QString extra;
    const QStringList techLibs = getTechLibraryAttachList(projName);
    if(!techLibs.isEmpty()) {
        extra += QStringLiteral("\tTech library: ") + techLibs.join(QStringLiteral(", ")) + QLatin1Char('\n');
        for(const QString &techLib : techLibs) {
            const QString corePath = resolveTechLibraryCorePath(techLib);
            if(!corePath.isEmpty()) {
                extra += QStringLiteral("\tTech ROOM (%1): ").arg(techLib) + corePath + QLatin1Char('\n');
                continue;
            }

            QString pdkRoot;
            for(const DoorPdkInfo &pdk : m_loadedPdks) {
                if(pdk.name.compare(techLib, Qt::CaseInsensitive) == 0) {
                    pdkRoot = pdk.rootPath;
                    break;
                }
            }
            if(!pdkRoot.isEmpty()) {
                extra += QStringLiteral("\tTech ROOM (%1): PDK %2 (no *.symbol.room under libs yet)\n")
                             .arg(techLib, QDir::toNativeSeparators(pdkRoot));
            }
            else {
                extra += QStringLiteral("\tTech ROOM (%1): (not found)\n").arg(techLib);
            }
        }
    }
    else {
        const QStringList usedBy = getDesignLibrariesUsingTech(projName);
        if(!usedBy.isEmpty()) {
            extra += QStringLiteral("\tRole: tech library (primitives)\n");
            extra += QStringLiteral("\tAttached to: ") + usedBy.join(QStringLiteral(", ")) + QLatin1Char('\n');
            const QString corePath = resolveTechLibraryCorePath(projName);
            if(!corePath.isEmpty()) {
                extra += QStringLiteral("\tSymbol cores: ") + corePath + QLatin1Char('\n');
            }
        }
        else {
            extra += QStringLiteral("\tTech library: (none)\n");
        }
    }

    showFolderInfo(QStringLiteral("Project"), projName, libPath, true, extra);
}

/*!******************************************************************************************************************
 * \brief Clears current buffer used for coping of data.
 *******************************************************************************************************************/
void MainWindow::clearCurrentCopyState()
{
    m_copyData.clear();
    m_currentCopyState = NONE;
}

/*!******************************************************************************************************************
 * \brief Adds project to the buffer for later coping.
 * \param projName     Name of the project (library) to be copied.
 *******************************************************************************************************************/
void MainWindow::addProjectToBeCopied(const QString &projName)
{
    m_copyData<<projName;
    m_currentCopyState = PROJECT;
}

/*!******************************************************************************************************************
 * \brief Merges project into a nested group.
 *******************************************************************************************************************/
void MainWindow::mergeProjectIntoGroup()
{
    QObject *object = QObject::sender();
    if(!object) {
        return;
    }

    QAction *action = static_cast<QAction*> (object);
    if(!action) {
        return;
    }

    QString targetProj = action->text();
    if(targetProj.isEmpty()) {
        return;
    }

    QTreeWidgetItem *targetId = getTreeItemByName(targetProj);
    if(!targetId) {
        return;
    }

    QTreeWidgetItem *sourceId = getTreeItemByName(!m_itemText.isEmpty() ? m_itemText : getCurrentUnionName());
    if(!sourceId) {
        return;
    }

    if(!sourceId->childCount() && targetId->childCount()) {
        std::swap(sourceId, targetId);
    }

    if(!sourceId->childCount()) {
        QTreeWidgetItem *item = new QTreeWidgetItem;
        item->setText(0, "GroupName");
        item->setFlags(item->flags() | Qt::ItemIsEditable);

        m_ui->treeLibs->takeTopLevelItem(m_ui->treeLibs->indexOfTopLevelItem(sourceId));
        m_ui->treeLibs->takeTopLevelItem(m_ui->treeLibs->indexOfTopLevelItem(targetId));

        QTreeWidgetItem *proj1 = new QTreeWidgetItem;
        proj1->setText(0, m_itemText);
        proj1->setFlags(proj1->flags() | Qt::ItemIsEditable);
        item->addChild(proj1);

        QTreeWidgetItem *proj2 = new QTreeWidgetItem;
        proj2->setText(0, targetProj);
        proj2->setFlags(proj2->flags() | Qt::ItemIsEditable);
        item->addChild(proj2);

        m_ui->treeLibs->addTopLevelItem(item);

        setStateChanged();
    }
    else {
        QTreeWidgetItem *proj2 = new QTreeWidgetItem;
        proj2->setText(0, targetProj);
        proj2->setFlags(proj2->flags() | Qt::ItemIsEditable);

        m_ui->treeLibs->takeTopLevelItem(m_ui->treeLibs->indexOfTopLevelItem(targetId));

        sourceId->addChild(proj2);

        setStateChanged();
    }

#if QT_VERSION >= 0x050000
    m_ui->treeLibs->sortByColumn(0, Qt::AscendingOrder);
#else
    m_ui->treeLibs->sortByColumn(0);
#endif
}

/*!******************************************************************************************************************
 * \brief Eliminates project from the nested group.
 *******************************************************************************************************************/
void MainWindow::removeFromGroup()
{
    QString projName = getCurrentLibraryName();
    if(projName.isEmpty()) {
        return;
    }

    QTreeWidgetItem *projId = getTreeItemByName(projName);
    if(!projId) {
        return;
    }

    QTreeWidgetItem *parentId = projId->parent();
    if(parentId) {
        QTreeWidgetItem *newProjId = new QTreeWidgetItem;
        newProjId->setText(0, projName);
        newProjId->setFlags(newProjId->flags() | Qt::ItemIsEditable);
        m_ui->treeLibs->addTopLevelItem(newProjId);

        parentId->takeChild(parentId->indexOfChild(projId));

        setStateChanged();
    }

#if QT_VERSION >= 0x050000
    m_ui->treeLibs->sortByColumn(0, Qt::AscendingOrder);
#else
    m_ui->treeLibs->sortByColumn(0);
#endif
}

/*!******************************************************************************************************************
 * \brief Delets group (nested projects) from the tree widget.
 *******************************************************************************************************************/
void MainWindow::removeGroupUnion()
{
    QString groupName = getCurrentUnionName();
    if(groupName.isEmpty()) {
        return;
    }

    for(int i = 0; i < m_ui->treeLibs->topLevelItemCount(); ++i) {
        QTreeWidgetItem *groupId = m_ui->treeLibs->topLevelItem(i);
        if(!groupId) {
            continue;
        }

        QString curItemName = groupId->text(0);
        if(curItemName == groupName) {
            while(groupId->childCount()) {
                int childIndex = groupId->childCount()-1;
                QTreeWidgetItem *childId = groupId->child(childIndex);
                if(!childId) {
                    continue;
                }

                QString projName = childId->text(0);
                if(projName.isEmpty()) {
                    continue;
                }

                QTreeWidgetItem *newProjId = new QTreeWidgetItem;
                newProjId->setText(0, projName);
                newProjId->setFlags(newProjId->flags() | Qt::ItemIsEditable);
                m_ui->treeLibs->addTopLevelItem(newProjId);

                groupId->takeChild(childIndex);
            }

            m_ui->treeLibs->takeTopLevelItem(i);

            setStateChanged();
        }
    }

#if QT_VERSION >= 0x050000
    m_ui->treeLibs->sortByColumn(0, Qt::AscendingOrder);
#else
    m_ui->treeLibs->sortByColumn(0);
#endif
}

/*!******************************************************************************************************************
 * \brief Attaches a tech/primitive library from this project to the selected design library.
 *******************************************************************************************************************/
void MainWindow::attachTechLibrary()
{
    const QString designLib = getCurrentLibraryName();
    if(designLib.isEmpty()) {
        error(tr("Select a project library first."));
        return;
    }

    const QStringList already = getTechLibraryAttachList(designLib);
    QStringList candidates = registeredLibraryNames();
    // PDK roots are excluded from registeredLibraryNames(); still offer them so
    // attach(design, "ihp-sg13g2") can resolve symbol cores via the PDK libs.
    for(const DoorPdkInfo &pdk : m_loadedPdks) {
        if(!pdk.name.isEmpty() && !candidates.contains(pdk.name)) {
            candidates << pdk.name;
        }
    }
    candidates.removeAll(designLib);
    for(const QString &tech : already) {
        candidates.removeAll(tech);
    }
    candidates.sort(Qt::CaseInsensitive);

    if(candidates.isEmpty()) {
        if(!already.isEmpty()) {
            QMessageBox::information(this,
                                     tr("Attach Tech Library"),
                                     tr("All other libraries are already attached to '%1':\n%2")
                                         .arg(designLib, already.join(QStringLiteral(", "))));
        }
        else {
            QMessageBox::information(this,
                                     tr("Attach Tech Library"),
                                     tr("No other libraries in this project.\n"
                                        "Add a tech library (e.g. sg13g2_pr) via define() first."));
        }
        return;
    }

    bool ok = false;
    const QString label = already.isEmpty()
        ? tr("Tech library for '%1':").arg(designLib)
        : tr("Add tech library for '%1'\n(already: %2):")
              .arg(designLib, already.join(QStringLiteral(", ")));
    const QString techLib = QInputDialog::getItem(this,
                                                  tr("Attach Tech Library"),
                                                  label,
                                                  candidates,
                                                  0,
                                                  false,
                                                  &ok);
    if(!ok || techLib.trimmed().isEmpty()) {
        return;
    }

    addTechLibraryAttach(designLib, techLib.trimmed());
    setStateChanged();

    if(!m_currentProjFile.isEmpty()) {
        saveProjectFile(m_currentProjFile);
    }

    info(tr("Attached tech library '%1' to '%2'.").arg(techLib.trimmed(), designLib));
}

/*!******************************************************************************************************************
 * \brief Removes one tech library attachment from the selected design library.
 *******************************************************************************************************************/
void MainWindow::detachTechLibrary()
{
    const QString designLib = getCurrentLibraryName();
    if(designLib.isEmpty()) {
        return;
    }

    QStringList techs = getTechLibraryAttachList(designLib);
    if(techs.isEmpty()) {
        return;
    }

    QString toRemove = techs.first();
    if(techs.size() > 1) {
        bool ok = false;
        toRemove = QInputDialog::getItem(this,
                                         tr("Detach Tech Library"),
                                         tr("Detach from '%1':").arg(designLib),
                                         techs,
                                         0,
                                         false,
                                         &ok);
        if(!ok || toRemove.trimmed().isEmpty()) {
            return;
        }
        toRemove = toRemove.trimmed();
    }

    techs.removeAll(toRemove);
    if(techs.isEmpty()) {
        clearTechLibraryAttach(designLib);
    }
    else {
        m_properties->set(techAttachPropertyKey(designLib), techs.join(QLatin1Char(';')));
    }
    setStateChanged();

    if(!m_currentProjFile.isEmpty()) {
        saveProjectFile(m_currentProjFile);
    }

    info(tr("Detached tech library '%1' from '%2'.").arg(toRemove, designLib));
}
