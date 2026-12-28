#pragma once

#include <QObject>

#include "../backup/backupmanager.h"
#include "../database/databasemanager.h"
#include "syncmanager.h"
#include "syncrepository.h"

/**
 * The first start with an empty library file, until the user has chosen between
 * a new library and one from a backup.
 *
 * Synchronisation is paused from the construction on, so make this before
 * anything that can start an exchange. An empty library would otherwise meet the
 * server with the settings of the one that the user is about to load.
 */
class FirstStart : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool chosen READ chosen NOTIFY chosenChanged)

public:
    explicit FirstStart(SyncManager &sync, QObject *parent = nullptr)
        : QObject(parent)
        , m_sync(sync)
        , m_chosen(DatabaseManager::instance().isChosen())
    {
        if (!m_chosen)
            m_sync.setPaused(true);
    }

    bool chosen() const { return m_chosen; }

    /** Whether the library has something to lose: a load may have worked, and
     *  only the choice not. Also when that cannot be told. */
    Q_INVOKABLE bool holdsBooks() const
    {
        return SyncRepository(DatabaseManager::instance().database()).bookCount() != 0;
    }

    /** The library is the one the user wants. False when that cannot be stored:
     *  the question stays open then, and synchronisation paused. */
    Q_INVOKABLE bool choose()
    {
        if (!m_chosen) {
            if (!DatabaseManager::instance().setChosen())
                return false;
            m_chosen = true;
            emit chosenChanged();
            m_sync.setPaused(false);
        }
        return true;
    }

signals:
    void chosenChanged();

private:
    SyncManager &m_sync;
    bool m_chosen;
};

/**
 * No synchronisation while a restore runs, nor afterwards without a choice.
 *
 * Asked when it ends rather than remembered from before: the window chooses at
 * that same moment, and may have done so already.
 */
inline void pauseDuringRestores(BackupManager &backup, SyncManager &sync, const FirstStart &first)
{
    QObject::connect(&backup, &BackupManager::restoreStarted, &sync, [&sync] { sync.setPaused(true); });
    QObject::connect(&backup, &BackupManager::restoreFinished, &sync,
                     [&sync, &first] { sync.setPaused(!first.chosen()); });
}
