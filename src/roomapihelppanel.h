#ifndef ROOMAPIHELPPANEL_H
#define ROOMAPIHELPPANEL_H

#include "roomapidocindex.h"

#include <QUrl>
#include <QWidget>

class QLineEdit;
class QListWidget;
class QTextBrowser;
class QToolButton;
class MainWindow;

/*!*********************************************************************************************************************
 * \brief Full-height ROOM Python API help browser (Project Editor style) with search.
 **********************************************************************************************************************/
class RoomApiHelpPanel : public QWidget
{
    Q_OBJECT

public:
    explicit RoomApiHelpPanel(MainWindow *parent = nullptr);

    RoomApiDocIndex *docIndex();
    const RoomApiDocIndex *docIndex() const;

    void ensureLoaded();
    void showHome();
    void showClasses();
    void navigateToSymbol(const QString &symbol);
    /*! Fill search box, filter hits, and open the best matching docs page (Qt Creator–style F1). */
    void searchAndShow(const QString &query);
    void navigateToUrl(const QUrl &url);

signals:
    void closeRequested();

private slots:
    void onHome();
    void onBack();
    void onForward();
    void onClasses();
    void onSearchEdited(const QString &text);
    void onSearchReturn();
    void onHitActivated();
    void onAnchorClicked(const QUrl &url);
    void onClose();

private:
    bool urlAllowed(const QUrl &url) const;
    void updateNavButtons();
    void pushHistory(const QUrl &url);

    MainWindow *m_mainWindow = nullptr;
    RoomApiDocIndex m_index;
    QTextBrowser *m_browser = nullptr;
    QLineEdit *m_search = nullptr;
    QListWidget *m_hits = nullptr;
    QToolButton *m_btnBack = nullptr;
    QToolButton *m_btnForward = nullptr;
    QWidget *m_hitsHost = nullptr;
    QUrl m_currentUrl;                 /*!< Last successfully loaded docs page (for relative links). */
    QList<QUrl> m_history;             /*!< Local history (setHtml does not keep QTextBrowser history). */
    int m_historyIndex = -1;
    bool m_navigatingHistory = false;
};

#endif // ROOMAPIHELPPANEL_H
