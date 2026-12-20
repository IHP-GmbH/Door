#include "projecteditor.h"
#include "ui_projecteditor.h"

#include "mainwindow.h"
#include "libfileparser.h"
#include "libdefine_utils.h"

#include "extension/variantfactory.h"
#include "extension/variantmanager.h"
#include "QtPropertyBrowser/qttreepropertybrowser.h"

#include <QAction>
#include <QBrush>
#include <QContextMenuEvent>
#include <QDir>
#include <QEvent>
#include <QFontMetrics>
#include <QMenu>
#include <QSizePolicy>
#include <QStyle>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QKeySequence>
#include <QMessageBox>
#include <QMouseEvent>
#include <QShortcut>
#include <QTimer>
#include <QTreeWidget>

ProjectEditor::ProjectEditor(MainWindow *parent)
    : QWidget(parent)
    , m_ui(new Ui::ProjectEditor)
    , m_mainWindow(parent)
{
    m_ui->setupUi(this);
    m_ui->labelTitle->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    m_ui->labelHelp->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_ui->labelHelp->setWordWrap(false);
    m_ui->verticalLayout->setStretch(m_ui->verticalLayout->indexOf(m_ui->editorSplitter), 1);
    m_ui->editorSplitter->setStretchFactor(0, 1);
    m_ui->editorSplitter->setStretchFactor(1, 2);
    m_ui->editorSplitter->setSizes({180, 360});
    for (QPushButton *button : {m_ui->btnAddLibrary, m_ui->btnRemoveLibrary, m_ui->btnAddPath,
                                m_ui->btnRemovePath, m_ui->btnSave, m_ui->btnClose}) {
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }

    m_browser = new QtTreePropertyBrowser(m_ui->browserHost);
    m_browser->setResizeMode(QtTreePropertyBrowser::Interactive);
    m_browser->setPropertiesWithoutValueMarked(true);
    m_browser->setHeaderVisible(true);
    if (QTreeWidget *tree = m_browser->findChild<QTreeWidget *>()) {
        tree->setHeaderLabels({tr("Name"), tr("Path")});
        tree->header()->setStretchLastSection(true);
    }
    m_ui->browserLayout->addWidget(m_browser);

    m_manager = new VariantManager(m_browser);
    QtVariantEditorFactory *factory = new VariantFactory(m_browser);
    m_browser->setFactoryForManager(static_cast<QtVariantPropertyManager *>(m_manager), factory);

    m_paths = m_manager->addProperty(QtVariantPropertyManager::groupTypeId(), tr("Paths"));
    m_browser->addProperty(m_paths);

    connect(m_ui->libraryTree, &QTreeWidget::itemSelectionChanged, this, &ProjectEditor::onLibrarySelectionChanged);
    connect(m_manager, &VariantManager::valueChanged, this, &ProjectEditor::onPathValueChanged);
    connect(m_browser, &QtTreePropertyBrowser::currentItemChanged,
            this, &ProjectEditor::onBrowserCurrentItemChanged);

    m_ui->libraryTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_ui->libraryTree, &QTreeWidget::customContextMenuRequested,
            this, &ProjectEditor::onLibraryContextMenu);

    // Capture the pressed tree row itself (not browser currentItem — that lags / clears on focus steal).
    m_browserTree = m_browser->findChild<QTreeWidget *>();
    if (m_browserTree) {
        m_browserTree->viewport()->installEventFilter(this);
        m_browserTree->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(m_browserTree, &QTreeWidget::customContextMenuRequested,
                this, &ProjectEditor::onBrowserContextMenu);
        connect(m_browserTree, &QTreeWidget::itemPressed, this,
                [this](QTreeWidgetItem *item, int) { rememberPathFromTreeItem(item); });
        connect(m_browserTree, &QTreeWidget::itemClicked, this,
                [this](QTreeWidgetItem *item, int) { rememberPathFromTreeItem(item); });
        connect(m_browserTree, &QTreeWidget::currentItemChanged, this,
                [this](QTreeWidgetItem *current, QTreeWidgetItem *) {
                    rememberPathFromTreeItem(current);
                });
    }

    // Delete removes a define() row only while the path tree has focus.
    // While a path QLineEdit is open, Delete must edit the text, not drop the row.
    if (m_browserTree) {
        auto *delShortcut = new QShortcut(QKeySequence::Delete, m_browserTree);
        delShortcut->setContext(Qt::WidgetShortcut);
        connect(delShortcut, &QShortcut::activated, this, &ProjectEditor::on_btnRemovePath_clicked);
    }

    updateToolbarLabels();
}

ProjectEditor::~ProjectEditor()
{
    delete m_ui;
}

bool ProjectEditor::eventFilter(QObject *watched, QEvent *event)
{
    if (m_browserTree && watched == m_browserTree->viewport()) {
        if (event->type() == QEvent::MouseButtonPress
            || event->type() == QEvent::MouseButtonRelease) {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (QTreeWidgetItem *item = m_browserTree->itemAt(mouse->pos())) {
                rememberPathFromTreeItem(item);
            }
            // Right-click: our menu only (block QLineEdit/editor default Undo/Redo menu).
            if (event->type() == QEvent::MouseButtonPress
                && mouse->button() == Qt::RightButton) {
                onBrowserContextMenu(mouse->pos());
                return true;
            }
        }
        if (event->type() == QEvent::ContextMenu) {
            const auto *ce = static_cast<QContextMenuEvent *>(event);
            onBrowserContextMenu(ce->pos());
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ProjectEditor::reloadFromDisk()
{
    m_filePath = m_mainWindow ? m_mainWindow->getCurrentProjectFile() : QString();

    QVector<LibraryEntry> libraries;
    if (!m_filePath.isEmpty()) {
        LibFileParser parser;
        if (parser.parseFile(m_filePath)) {
            for (const LibDefinition &def : parser.data().definitions) {
                const QString libName = def.name.trimmed();
                const QString path = def.path.trimmed();
                if (libName.isEmpty() || path.isEmpty()) {
                    continue;
                }

                int index = -1;
                for (int i = 0; i < libraries.size(); ++i) {
                    if (libraries.at(i).name == libName) {
                        index = i;
                        break;
                    }
                }
                if (index < 0) {
                    LibraryEntry entry;
                    entry.name = libName;
                    libraries.append(entry);
                    index = libraries.size() - 1;
                }
                libraries[index].paths.append(path);
            }
        }
    }

    setLibraries(libraries);
    m_modified = false;
    if (!m_filePath.isEmpty()) {
        m_ui->labelTitle->setText(tr("Project Editor — %1").arg(QFileInfo(m_filePath).fileName()));
    }
    else {
        m_ui->labelTitle->setText(tr("Project Editor"));
    }
}

bool ProjectEditor::confirmHide()
{
    if (!m_modified) {
        return true;
    }

    const QMessageBox::StandardButton answer = QMessageBox::question(
        this,
        tr("Project Editor"),
        tr("The project has been modified.\nDo you want to save your changes?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);

    if (answer == QMessageBox::Save) {
        on_btnSave_clicked();
        return !m_modified;
    }
    if (answer == QMessageBox::Discard) {
        m_modified = false;
        return true;
    }
    return false;
}

void ProjectEditor::setLibraries(const QVector<LibraryEntry> &libraries)
{
    m_loading = true;
    m_currentLibrary = -1;
    m_libraries = libraries;
    m_ui->libraryTree->clear();

    for (int i = 0; i < m_libraries.size(); ++i) {
        auto *item = new QTreeWidgetItem(m_ui->libraryTree);
        item->setData(0, Qt::UserRole, i);
        refreshLibraryLabel(i);
    }

    m_loading = false;
    if (m_ui->libraryTree->topLevelItemCount() > 0) {
        m_ui->libraryTree->setCurrentItem(m_ui->libraryTree->topLevelItem(0));
    }
    else {
        showLibrary(-1);
    }
}

void ProjectEditor::flushCurrentPaths()
{
    if (m_currentLibrary < 0 || m_currentLibrary >= m_libraries.size() || !m_paths) {
        return;
    }

    QStringList paths;
    const QList<QtProperty *> properties = m_paths->subProperties();
    for (QtProperty *property : properties) {
        const QString path = m_manager->value(property).toString().trimmed();
        if (!path.isEmpty()) {
            paths.append(path);
        }
    }
    m_libraries[m_currentLibrary].paths = paths;
}

void ProjectEditor::showLibrary(int index)
{
    m_loading = true;
    m_lastPathProperty = nullptr;
    updateToolbarLabels();
    const QList<QtProperty *> existing = m_paths->subProperties();
    for (QtProperty *property : existing) {
        m_paths->removeSubProperty(property);
        delete property;
    }

    m_currentLibrary = index;
    if (index >= 0 && index < m_libraries.size()) {
        m_paths->setPropertyName(m_libraries.at(index).name);
        for (const QString &path : m_libraries.at(index).paths) {
            addPathProperty(path);
        }
    }
    else {
        m_paths->setPropertyName(tr("Paths"));
    }

    const QList<QtBrowserItem *> top = m_browser->topLevelItems();
    for (QtBrowserItem *item : top) {
        m_browser->setExpanded(item, true);
    }
    fitNameColumn();
    m_loading = false;
}

void ProjectEditor::fitNameColumn()
{
    QTreeWidget *tree = m_browser ? m_browser->findChild<QTreeWidget *>() : nullptr;
    if (!tree) {
        return;
    }

    QFontMetrics metrics(tree->font());
    int textWidth = metrics.horizontalAdvance(tr("Paths"));
    for (const LibraryEntry &library : m_libraries) {
        textWidth = qMax(textWidth, metrics.horizontalAdvance(library.name));
    }

    const int extra = tree->indentation()
        + tree->style()->pixelMetric(QStyle::PM_FocusFrameHMargin) * 2
        + 8;
    if (tree->header()->count() > 0) {
        m_browser->setSplitterPosition(textWidth + extra);
    }
}

void ProjectEditor::refreshLibraryLabel(int index)
{
    if (index < 0 || index >= m_libraries.size()) {
        return;
    }

    int missing = 0;
    for (const QString &path : m_libraries.at(index).paths) {
        if (!pathExists(path)) {
            ++missing;
        }
    }

    QString label = m_libraries.at(index).name;
    if (missing > 0) {
        label += tr(" (%1 missing)").arg(missing);
    }

    for (int row = 0; row < m_ui->libraryTree->topLevelItemCount(); ++row) {
        QTreeWidgetItem *item = m_ui->libraryTree->topLevelItem(row);
        if (item && item->data(0, Qt::UserRole).toInt() == index) {
            item->setText(0, label);
            item->setForeground(0, missing > 0 ? QBrush(Qt::red) : QBrush());
            break;
        }
    }
}

QtVariantProperty *ProjectEditor::addPathProperty(const QString &path)
{
    const bool wildcard = libdefine::isWildcardDefinePath(path);
    QtVariantProperty *item = m_manager->addProperty(VariantManager::filePathTypeId(), pathLabel(path));
    item->setWhatsThis(wildcard ? QStringLiteral("folder") : QStringLiteral("file"));
    item->setAttribute(QStringLiteral("filter"), viewFileFilter());
    item->setValue(QDir::toNativeSeparators(path));
    item->setToolTip(pathExists(path) ? tr("Path exists") : tr("Path is in the project file but was not loaded"));
    item->setStatusTip(wildcard ? QStringLiteral("wildcard") : QString());
    m_paths->addSubProperty(item);
    return item;
}

QString ProjectEditor::pathLabel(const QString &path) const
{
    QString label = QFileInfo(path).fileName();
    if (label.isEmpty()) {
        label = tr("Path");
    }
    if (!pathExists(path)) {
        label += tr(" (missing)");
    }
    return label;
}

bool ProjectEditor::pathExists(const QString &path) const
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    if (libdefine::isWildcardDefinePath(trimmed)) {
        if (m_filePath.isEmpty()) {
            return false;
        }
        return !libdefine::wildcardScanRoot(QFileInfo(m_filePath).absolutePath(), trimmed).isEmpty();
    }

    return QFileInfo(trimmed).exists();
}

void ProjectEditor::refreshPathLabel(QtProperty *property)
{
    if (!property || m_manager->propertyType(property) != VariantManager::filePathTypeId()) {
        return;
    }

    const QString path = m_manager->value(property).toString();
    const QString label = pathLabel(path);
    if (property->propertyName() != label) {
        property->setPropertyName(label);
    }
    property->setToolTip(pathExists(path)
                             ? tr("Path exists")
                             : tr("Path is in the project file but was not loaded"));
}

QList<QPair<QString, QString>> ProjectEditor::collectEntries() const
{
    QList<QPair<QString, QString>> entries;
    for (const LibraryEntry &library : m_libraries) {
        for (const QString &path : library.paths) {
            if (library.name.trimmed().isEmpty() || path.trimmed().isEmpty()) {
                continue;
            }
            entries.append(qMakePair(library.name.trimmed(), QDir::toNativeSeparators(path.trimmed())));
        }
    }
    return entries;
}

QString ProjectEditor::viewFileFilter() const
{
    return tr("Library files (*.room *.sch *.sym *.gds *.oas *.lstr);;All files (*)");
}

bool ProjectEditor::saveToFile(const QString &filePath)
{
    if (!m_mainWindow || filePath.isEmpty()) {
        return false;
    }

    flushCurrentPaths();
    const QList<QPair<QString, QString>> entries = collectEntries();
    m_mainWindow->m_ignoreProjectFileChange = true;
    const bool saved = m_mainWindow->saveProjectEntriesToFile(filePath, entries, true);
    if (saved) {
        QTimer::singleShot(100, m_mainWindow, [mw = m_mainWindow]() {
            mw->m_ignoreProjectFileChange = false;
        });
    }
    else {
        m_mainWindow->m_ignoreProjectFileChange = false;
        return false;
    }

    m_filePath = QFileInfo(filePath).absoluteFilePath();
    m_mainWindow->loadProjectFile(m_filePath);
    m_modified = false;
    reloadFromDisk();
    return true;
}

void ProjectEditor::on_btnAddLibrary_clicked()
{
    // Path/cell selected → Add means add another define() path, not a library.
    if (selectedPathProperty()) {
        on_btnAddPath_clicked();
        return;
    }

    bool ok = false;
    const QString name = QInputDialog::getText(this,
                                                tr("Add Library"),
                                                tr("Library name:"),
                                                QLineEdit::Normal,
                                                QString(),
                                                &ok).trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }

    flushCurrentPaths();
    LibraryEntry entry;
    entry.name = name;
    m_libraries.append(entry);
    const int index = m_libraries.size() - 1;

    auto *item = new QTreeWidgetItem(m_ui->libraryTree);
    item->setData(0, Qt::UserRole, index);
    refreshLibraryLabel(index);
    m_ui->libraryTree->setCurrentItem(item);
    m_modified = true;
    updateToolbarLabels();
}

void ProjectEditor::on_btnRemoveLibrary_clicked()
{
    // Path row selected on the right → remove that define() only (common expectation).
    if (selectedPathProperty()) {
        on_btnRemovePath_clicked();
        return;
    }

    QTreeWidgetItem *item = m_ui->libraryTree->currentItem();
    if (!item) {
        return;
    }

    const int index = item->data(0, Qt::UserRole).toInt();
    if (index < 0 || index >= m_libraries.size()) {
        return;
    }

    const QString libName = m_libraries.at(index).name;
    const int pathCount = m_libraries.at(index).paths.size();
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this,
        tr("Remove Library"),
        tr("Remove library '%1' and its %2 define() path(s) from the project file?\n"
           "Files and folders on disk are not deleted.")
            .arg(libName)
            .arg(pathCount),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    m_currentLibrary = -1;
    m_libraries.removeAt(index);
    setLibraries(m_libraries);
    m_modified = true;
    updateToolbarLabels();
}

QString ProjectEditor::initialBrowseDir() const
{
    if (m_currentLibrary >= 0 && m_currentLibrary < m_libraries.size()) {
        for (const QString &path : m_libraries.at(m_currentLibrary).paths) {
            const QFileInfo fi(path);
            if (fi.exists()) {
                return fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
            }
            if (!fi.absolutePath().isEmpty()) {
                return fi.absolutePath();
            }
        }
    }
    if (!m_filePath.isEmpty()) {
        return QFileInfo(m_filePath).absolutePath();
    }
    return m_mainWindow ? m_mainWindow->getCurrentProjectDirectory() : QString();
}

bool ProjectEditor::isPathProperty(QtProperty *property) const
{
    if (!property || property == m_paths || !m_manager || !m_paths) {
        return false;
    }
    if (m_manager->propertyType(property) != VariantManager::filePathTypeId()) {
        return false;
    }
    // Must belong to the currently shown library group.
    return m_paths->subProperties().contains(property);
}

QtProperty *ProjectEditor::propertyForTreeItem(QTreeWidgetItem *item) const
{
    if (!item || !m_paths || !m_manager) {
        return nullptr;
    }
    // Top-level row is the library group, not a define() path.
    if (!item->parent()) {
        return nullptr;
    }

    const QString name = item->text(0);
    const QString pathCol = QDir::toNativeSeparators(item->text(1).trimmed());
    QtProperty *nameOnlyMatch = nullptr;
    for (QtProperty *property : m_paths->subProperties()) {
        if (!isPathProperty(property) || property->propertyName() != name) {
            continue;
        }
        const QString value = QDir::toNativeSeparators(m_manager->value(property).toString().trimmed());
        if (!pathCol.isEmpty() && pathCol == value) {
            return property;
        }
        nameOnlyMatch = property;
    }
    return nameOnlyMatch;
}

void ProjectEditor::rememberPathSelection(QtProperty *property)
{
    if (isPathProperty(property)) {
        m_lastPathProperty = property;
    }
    else if (!property || property == m_paths) {
        m_lastPathProperty = nullptr;
    }
    updateToolbarLabels();
}

void ProjectEditor::rememberPathFromTreeItem(QTreeWidgetItem *item)
{
    if (!item) {
        return;
    }
    if (QtProperty *property = propertyForTreeItem(item)) {
        m_lastPathProperty = property;
    }
    else if (!item->parent()) {
        // Clicked the library group header — clear path selection.
        m_lastPathProperty = nullptr;
    }
    updateToolbarLabels();
}

void ProjectEditor::updateToolbarLabels()
{
    if (!m_ui) {
        return;
    }

    const bool pathSelected = selectedPathProperty() != nullptr;
    if (pathSelected) {
        m_ui->btnAddLibrary->setText(tr("Add"));
        m_ui->btnRemoveLibrary->setText(tr("Remove"));
        m_ui->btnAddLibrary->setToolTip(tr("Add a file or folder path as define() in the project file"));
        m_ui->btnRemoveLibrary->setToolTip(
            tr("Remove the selected define() path from the project file (does not delete files on disk)"));
    }
    else {
        m_ui->btnAddLibrary->setText(tr("Add Library"));
        m_ui->btnRemoveLibrary->setText(tr("Remove Library"));
        m_ui->btnAddLibrary->setToolTip(tr("Add a library name to the project file"));
        m_ui->btnRemoveLibrary->setToolTip(
            tr("Remove the library and its define() lines from the project file (does not delete folders on disk)"));
    }
}

void ProjectEditor::onBrowserContextMenu(const QPoint &pos)
{
    if (!m_browserTree) {
        return;
    }

    QTreeWidgetItem *item = m_browserTree->itemAt(pos);
    if (item) {
        m_browserTree->setCurrentItem(item);
        rememberPathFromTreeItem(item);
    }

    QMenu menu(this);
    const bool pathSelected = selectedPathProperty() != nullptr;

    QAction *addAct = menu.addAction(pathSelected ? tr("Add") : tr("Add Path…"));
    addAct->setEnabled(m_currentLibrary >= 0);
    QAction *removeAct = menu.addAction(pathSelected ? tr("Remove") : tr("Remove"));
    removeAct->setEnabled(pathSelected);
    menu.addSeparator();
    QAction *removeLibAct = menu.addAction(tr("Remove Library…"));
    removeLibAct->setEnabled(m_currentLibrary >= 0 && m_ui->libraryTree->currentItem());

    // Map is relative to the viewport when coming from the event filter.
    const QPoint globalPos = m_browserTree->viewport()->mapToGlobal(pos);
    QAction *chosen = menu.exec(globalPos);
    if (!chosen) {
        return;
    }
    if (chosen == addAct) {
        on_btnAddPath_clicked();
    }
    else if (chosen == removeAct) {
        on_btnRemovePath_clicked();
    }
    else if (chosen == removeLibAct) {
        // Force library removal even if a path row was selected for the menu.
        m_lastPathProperty = nullptr;
        updateToolbarLabels();
        on_btnRemoveLibrary_clicked();
    }
}

void ProjectEditor::onLibraryContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = m_ui->libraryTree->itemAt(pos);
    if (item) {
        m_ui->libraryTree->setCurrentItem(item);
    }

    QMenu menu(this);
    QAction *addLib = menu.addAction(tr("Add Library"));
    QAction *removeLib = menu.addAction(tr("Remove Library"));
    removeLib->setEnabled(item != nullptr);
    menu.addSeparator();
    QAction *addPath = menu.addAction(tr("Add Path…"));
    addPath->setEnabled(m_currentLibrary >= 0);

    QAction *chosen = menu.exec(m_ui->libraryTree->viewport()->mapToGlobal(pos));
    if (!chosen) {
        return;
    }
    if (chosen == addLib) {
        m_lastPathProperty = nullptr;
        updateToolbarLabels();
        on_btnAddLibrary_clicked();
    }
    else if (chosen == removeLib) {
        m_lastPathProperty = nullptr;
        updateToolbarLabels();
        on_btnRemoveLibrary_clicked();
    }
    else if (chosen == addPath) {
        on_btnAddPath_clicked();
    }
}

void ProjectEditor::onBrowserCurrentItemChanged(QtBrowserItem *item)
{
    if (!item) {
        updateToolbarLabels();
        return;
    }
    rememberPathSelection(item->property());
}

QtProperty *ProjectEditor::selectedPathProperty() const
{
    if (!m_browser || !m_paths || !m_manager) {
        return nullptr;
    }

    // Prefer last clicked path — toolbar buttons steal focus and clear live currentItem.
    if (isPathProperty(m_lastPathProperty)) {
        return m_lastPathProperty;
    }

    if (QtBrowserItem *current = m_browser->currentItem()) {
        if (isPathProperty(current->property())) {
            return current->property();
        }
    }

    // Last resort: match the internal tree's current row by name + path column.
    if (m_browserTree) {
        if (QTreeWidgetItem *ti = m_browserTree->currentItem()) {
            return propertyForTreeItem(ti);
        }
    }
    return nullptr;
}

void ProjectEditor::on_btnAddPath_clicked()
{
    if (m_currentLibrary < 0) {
        QMessageBox::information(this, tr("Project Editor"), tr("Select a library first."));
        return;
    }

    QMessageBox choice(this);
    choice.setWindowTitle(tr("Add to project file"));
    choice.setText(tr("Add a define() path to the project file only.\n"
                      "Nothing is copied or created on disk."));
    QPushButton *filesBtn = choice.addButton(tr("Add File(s)…"), QMessageBox::AcceptRole);
    QPushButton *folderBtn = choice.addButton(tr("Add Folder…"), QMessageBox::AcceptRole);
    choice.addButton(QMessageBox::Cancel);
    choice.exec();

    QStringList toAdd;
    const QString startDir = initialBrowseDir();
    if (choice.clickedButton() == filesBtn) {
        toAdd = QFileDialog::getOpenFileNames(this,
                                              tr("Add file path(s) to project"),
                                              startDir,
                                              viewFileFilter());
    }
    else if (choice.clickedButton() == folderBtn) {
        const QString dir = QFileDialog::getExistingDirectory(
            this,
            tr("Add library folder to project"),
            startDir);
        if (!dir.isEmpty()) {
            toAdd << dir;
        }
    }
    else {
        return;
    }

    if (toAdd.isEmpty()) {
        return;
    }

    for (const QString &path : toAdd) {
        addPathProperty(QDir::toNativeSeparators(path));
    }
    const QList<QtBrowserItem *> top = m_browser->topLevelItems();
    for (QtBrowserItem *item : top) {
        m_browser->setExpanded(item, true);
    }
    flushCurrentPaths();
    refreshLibraryLabel(m_currentLibrary);
    m_modified = true;
}

void ProjectEditor::on_btnRemovePath_clicked()
{
    QtProperty *property = selectedPathProperty();
    if (!property) {
        QMessageBox::information(this,
                                 tr("Project Editor"),
                                 tr("Select a path entry on the right, then Delete.\n"
                                    "This only removes the define() line from the project file."));
        return;
    }

    m_lastPathProperty = nullptr;
    m_paths->removeSubProperty(property);
    delete property;
    flushCurrentPaths();
    refreshLibraryLabel(m_currentLibrary);
    m_modified = true;
    updateToolbarLabels();
}

void ProjectEditor::on_btnClose_clicked()
{
    if (!confirmHide()) {
        return;
    }
    hide();
}

void ProjectEditor::on_btnSave_clicked()
{
    if (m_filePath.isEmpty()) {
        const QString initialDir = m_mainWindow ? m_mainWindow->getCurrentProjectDirectory() : QString();
        const QString filePath = QFileDialog::getSaveFileName(
            this,
            tr("Save project file"),
            initialDir,
            tr("DOOR project (*.projects *.lib);;All files (*)"));
        if (filePath.isEmpty()) {
            return;
        }
        saveToFile(filePath);
        return;
    }

    saveToFile(m_filePath);
}

void ProjectEditor::onLibrarySelectionChanged()
{
    if (m_loading) {
        return;
    }

    flushCurrentPaths();
    if (m_currentLibrary >= 0) {
        refreshLibraryLabel(m_currentLibrary);
    }

    QTreeWidgetItem *item = m_ui->libraryTree->currentItem();
    if (!item) {
        showLibrary(-1);
        return;
    }

    showLibrary(item->data(0, Qt::UserRole).toInt());
}

void ProjectEditor::onPathValueChanged(QtProperty *property, const QVariant &value)
{
    Q_UNUSED(value);
    if (m_loading) {
        return;
    }

    refreshPathLabel(property);
    flushCurrentPaths();
    refreshLibraryLabel(m_currentLibrary);
    m_modified = true;
}
