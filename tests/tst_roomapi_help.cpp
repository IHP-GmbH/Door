#include "tst_roomapi_help.h"
#include "mainwindow.h"
#include "roomapidocindex.h"
#include "roomapihelppanel.h"
#include <QFileInfo>
#include <QUrl>
#include <QtTest/QtTest>

/*!*********************************************************************************************************************
 * \brief RoomApiDocIndex load/search and RoomApiHelpPanel navigation smoke.
 **********************************************************************************************************************/
void RoomApiHelpTest::docIndexAndPanel()
{
    RoomApiDocIndex idx;
    const QString root = RoomApiDocIndex::resolveDocsRoot();
    if (!root.isEmpty() && QFileInfo(root).isDir()) {
        QVERIFY(idx.load(root) || !idx.isLoaded());
        if (idx.isLoaded()) {
            (void)idx.homeUrl();
            (void)idx.classesUrl();
            (void)idx.allSymbols();
            (void)idx.search(QStringLiteral("open"), 10);
            (void)idx.lookup(QStringLiteral("Database"));
            const RoomApiDocIndex::Entry *cml = idx.lookup(QStringLiteral("get_path"));
            QVERIFY(cml);
            const QString cmlHelp = RoomApiDocIndex::resolveCmlHelpFile();
            if (!cmlHelp.isEmpty()) {
                QCOMPARE(QFileInfo(cml->file).absoluteFilePath(), QFileInfo(cmlHelp).absoluteFilePath());
                QCOMPARE(cml->fragment, QStringLiteral("get_path"));
            }
        }
    } else {
        QVERIFY(!idx.load(QStringLiteral("C:/no/docs/here")));
    }

    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);
    RoomApiHelpPanel help(&w);
    help.ensureLoaded();
    help.showHome();
    help.showClasses();
    help.searchAndShow(QStringLiteral("open"));
    help.searchAndShow(QStringLiteral("get_path"));
    help.navigateToSymbol(QStringLiteral("Database"));
    help.navigateToUrl(QUrl(QStringLiteral("about:blank")));
}
