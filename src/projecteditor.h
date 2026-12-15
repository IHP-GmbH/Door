#ifndef PROJECTEDITOR_H
#define PROJECTEDITOR_H

#include <QWidget>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

class MainWindow;
class QtVariantProperty;
class QtProperty;
class QtBrowserItem;
class QtTreePropertyBrowser;
class VariantManager;
class QTreeWidget;
class QTreeWidgetItem;
class QEvent;

namespace Ui {
class ProjectEditor;
}

class ProjectEditor : public QWidget
{
    Q_OBJECT
public:
    explicit ProjectEditor(MainWindow *parent);
    ~ProjectEditor() override;

    void                                reloadFromDisk();
    bool                                confirmHide();

protected:
    bool                                eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void                                on_btnAddLibrary_clicked();
    void                                on_btnRemoveLibrary_clicked();
    void                                on_btnAddPath_clicked();
    void                                on_btnRemovePath_clicked();
    void                                on_btnSave_clicked();
    void                                on_btnClose_clicked();
    void                                onLibrarySelectionChanged();
    void                                onPathValueChanged(QtProperty *property, const QVariant &value);
    void                                onBrowserCurrentItemChanged(QtBrowserItem *item);
    void                                onBrowserContextMenu(const QPoint &pos);
    void                                onLibraryContextMenu(const QPoint &pos);

private:
    struct LibraryEntry {
        QString                         name;
        QStringList                     paths;
    };

    void                                setLibraries(const QVector<LibraryEntry> &libraries);
    void                                flushCurrentPaths();
    void                                showLibrary(int index);
    void                                refreshLibraryLabel(int index);
    void                                refreshPathLabel(QtProperty *property);
    void                                fitNameColumn();
    QtVariantProperty                  *addPathProperty(const QString &path);
    bool                                isPathProperty(QtProperty *property) const;
    QtProperty                         *selectedPathProperty() const;
    QtProperty                         *propertyForTreeItem(QTreeWidgetItem *item) const;
    void                                rememberPathSelection(QtProperty *property);
    void                                rememberPathFromTreeItem(QTreeWidgetItem *item);
    void                                updateToolbarLabels();
    bool                                pathExists(const QString &path) const;
    QString                             pathLabel(const QString &path) const;
    QList<QPair<QString, QString>>      collectEntries() const;
    bool                                saveToFile(const QString &filePath);
    QString                             viewFileFilter() const;
    QString                             initialBrowseDir() const;

private:
    Ui::ProjectEditor                    *m_ui = nullptr;
    MainWindow                           *m_mainWindow = nullptr;
    QtTreePropertyBrowser                *m_browser = nullptr;
    QTreeWidget                          *m_browserTree = nullptr; /*!< Internal tree of the property browser. */
    VariantManager                       *m_manager = nullptr;
    QtVariantProperty                    *m_paths = nullptr;
    QtProperty                           *m_lastPathProperty = nullptr; /*!< Survives focus loss on toolbar click. */
    QVector<LibraryEntry>                 m_libraries;
    int                                   m_currentLibrary = -1;
    QString                               m_filePath;
    bool                                  m_modified = false;
    bool                                  m_loading = false;
};

#endif // PROJECTEDITOR_H
