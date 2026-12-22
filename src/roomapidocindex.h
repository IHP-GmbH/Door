#ifndef ROOMAPIDOCINDEX_H
#define ROOMAPIDOCINDEX_H

#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

/*!*********************************************************************************************************************
 * \brief Offline index of Room Python API HTML docs (lookup, search, autocomplete symbols).
 **********************************************************************************************************************/
class RoomApiDocIndex
{
public:
    struct Entry {
        QString name;      /*!< Bare symbol (e.g. open, Database, cell_names). */
        QString display;   /*!< Human label (e.g. Database.open(path)). */
        QString file;      /*!< Relative HTML file under docs root. */
        QString fragment;  /*!< Optional #anchor without '#'. */
        QString snippet;   /*!< Short description / context. */
    };

    /*! Resolve docs/html root (RoomPath checkout, sibling, or bundled next to door). */
    static QString resolveDocsRoot(const QString &appDirHint = QString());
    /*! Door Command Line help page for get_path / define / undefine / load. */
    static QString resolveCmlHelpFile(const QString &appDirHint = QString());

    bool load(const QString &docsRoot);
    bool isLoaded() const { return m_loaded; }
    QString docsRoot() const { return m_docsRoot; }
    QUrl homeUrl() const;
    QUrl classesUrl() const;
    QUrl urlFor(const Entry &entry) const;

    /*! Exact / case-insensitive / dotted-tail match (room.open → open). */
    const Entry *lookup(const QString &symbol) const;
    QVector<Entry> search(const QString &query, int limit = 80) const;
    QStringList allSymbols() const;

private:
    void clear();
    void addSeedEntries();
    void indexHtmlFile(const QString &fileName, const QString &html);
    void addEntry(const Entry &entry);

    QString m_docsRoot;
    bool m_loaded = false;
    QVector<Entry> m_entries;
};

#endif // ROOMAPIDOCINDEX_H
