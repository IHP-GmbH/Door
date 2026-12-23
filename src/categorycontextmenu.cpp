#include <QMenu>
#include <QFile>
#include <QDebug>
#include <QScreen>
#include <QProcess>
#include <QDateTime>
#include <QFileInfo>
#include <QSettings>
#include <QMouseEvent>
#include <QTextStream>
#include <QFileDialog>
#include <QInputDialog>
#include <QKeySequence>
#include <QGuiApplication>
#include <QListWidgetItem>

#include "mainwindow.h"
#include "sessionlog.h"
#include "ui_mainwindow.h"

/*!*********************************************************************************************************************
 * \brief Displays menu for category widget.
 * \param pos       Point(x, y) where menu will be displayed.
 **********************************************************************************************************************/
void MainWindow::showCategoryMenu(const QPoint &pos)
{
    const QString libPath = getCurrentLibraryPath();
    if(!QFileInfo(libPath).exists()) {
        return;
    }

    QMouseEvent event(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    mousePressEvent(&event);

    QMenu *menu = new QMenu(this);

    QAction *group = new QAction(tr("&Create..."), this);
    group->setIcon(QIcon(":/icons/category.svg"));
    group->setStatusTip(tr("Create new category."));
    connect(group, &QAction::triggered, this, &MainWindow::addNewCategory);
    menu->addAction(group);

    QList<QTreeWidgetItem *> items = m_ui->listCategories->selectedItems();
    if(items.count()) {
        menu->addSeparator();

        QAction *editGroup = new QAction(tr("&Edit..."), this);
        editGroup->setStatusTip(tr("Edit category membership."));
        connect(editGroup, &QAction::triggered, this, &MainWindow::editSelectedCategory);
        menu->addAction(editGroup);

        QAction *renameGroup = new QAction(tr("&Rename"), this);
        renameGroup->setShortcut(QKeySequence(Qt::Key_F2));
        renameGroup->setStatusTip(tr("Rename category."));
        connect(renameGroup, &QAction::triggered, this, &MainWindow::renameSelectedCategory);
        menu->addAction(renameGroup);

        QAction *openGroup = new QAction(tr("Open in &Editor"), this);
        openGroup->setStatusTip(tr("Open the category file in the external editor."));
        connect(openGroup, &QAction::triggered, this, &MainWindow::openSelectedCategoryFile);
        menu->addAction(openGroup);

        QAction *delGroup = new QAction(tr("&Delete"), this);
        delGroup->setIcon(QIcon(":/icons/delete.svg"));
        delGroup->setShortcut(QKeySequence::Delete);
        delGroup->setStatusTip(tr("Delete category."));
        delGroup->setShortcutContext(Qt::WidgetShortcut);
        connect(delGroup, &QAction::triggered, this, &MainWindow::removeSelectedCategory);
        menu->addAction(delGroup);
        addAction(delGroup);

        QAction *groupInfo = new QAction(tr("&Info"), this);
        groupInfo->setIcon(QIcon(":/icons/info.svg"));
        groupInfo->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
        groupInfo->setStatusTip(tr("Show category information."));
        groupInfo->setShortcutContext(Qt::WidgetShortcut);
        connect(groupInfo, &QAction::triggered, this, &MainWindow::showCategoryInfo);
        menu->addAction(groupInfo);
        addAction(groupInfo);
    }

    menu->exec(QCursor::pos());

    delete menu;
}

/*!*********************************************************************************************************************
 * \brief Creates new category and adds it to the tree widget.
 **********************************************************************************************************************/
void MainWindow::addNewCategory()
{
    QString libPath = getCurrentLibraryPath();
    if(!QFileInfo(libPath).isDir()) {
        return;
    }

    QString catPath = QDir::toNativeSeparators(libPath + "/Category.group");
    if(QFileInfo(catPath).exists()) {
        catPath = generateCopyName("Category", libPath, ".group");
    }

    if(!createNewFile(catPath)) {
        return;
    }

    QString catName = QFileInfo(catPath).completeBaseName();
    logLmCommand(QStringLiteral("category_create(%1, %2)")
                     .arg(SessionLog::pyQuote(getCurrentLibraryName()), SessionLog::pyQuote(catName)));

    QTreeWidgetItem *catId = new QTreeWidgetItem;
    catId->setText(0, catName);
    m_ui->listCategories->addTopLevelItem(catId);

#if QT_VERSION >= 0x050000
    m_ui->listCategories->sortByColumn(0, Qt::AscendingOrder);
#else
    m_ui->listCategories->sortByColumn(0);
#endif
}

/*!*********************************************************************************************************************
 * \brief Removes selected category.
 **********************************************************************************************************************/
void MainWindow::removeSelectedCategory()
{
    QString libPath = getCurrentLibraryPath();
    if(!QFileInfo(libPath).isDir()) {
        return;
    }

    QList<QTreeWidgetItem *> items = m_ui->listCategories->selectedItems();
    if(!items.count()) {
        return;
    }

    bool deleteCats = false;
    if(!promptDeleteChoice(&deleteCats)) {
        return;
    }

    for(int i = 0; i < items.count(); ++i) {
        QTreeWidgetItem *catId = items[i];
        if(!catId) {
            continue;
        }

        QString refText = catId->text(0);
        for(int j = 0; j < m_ui->listCategories->topLevelItemCount(); ++j) {
            QTreeWidgetItem *item = m_ui->listCategories->topLevelItem(j);
            if(refText == item->text(0)) {
                if(deleteCats) {
                    QString catPath = QDir::toNativeSeparators(libPath + "/" + refText + ".group");
                    if(QFileInfo(catPath).exists()) {
                        logLmCommand(QStringLiteral("category_delete(%1, %2)")
                                         .arg(SessionLog::pyQuote(getCurrentLibraryName()),
                                              SessionLog::pyQuote(refText)));
                        info(QString("Removing category '%1'").arg(catPath), false);
                        QFile::remove(catPath);
                    }
                }

                m_ui->listCategories->takeTopLevelItem(j);
                break;
            }
        }
    }
}

/*!*********************************************************************************************************************
 * \brief Prints category file Unix information into the MainWindow output window.
 **********************************************************************************************************************/
void MainWindow::showCategoryInfo()
{
    QString catName = getCurrentCategoryName();
    if(catName.isEmpty()) {
        return;
    }

    QString libPath = getCurrentLibraryPath();
    if(!QFileInfo(libPath).isDir()) {
        return;
    }

    QString catPath = QDir::toNativeSeparators(libPath + "/" + catName + ".group");
    if(!QFileInfo(catPath).exists()) {
        return;
    }

    showFolderInfo("Category", catName, catPath, true);
}
