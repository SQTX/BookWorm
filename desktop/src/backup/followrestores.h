#pragma once

#include "../achievements/achievementmanager.h"
#include "../controllers/bookcontroller.h"
#include "../loans/loanmanager.h"
#include "../statistics/statisticsprovider.h"
#include "backupmanager.h"

/**
 * A restored library is another one, and each of these keeps a part of it in
 * memory: they read it again before the window hears that the restore is done.
 *
 * Achievements before the books, whose changes lead to a recheck: until they are
 * read again, what the old library had not earned would pass for news.
 */
inline void followRestores(BackupManager &backup, LoanManager &loans, AchievementManager &achievements,
                           BookController &books, StatisticsProvider &statistics)
{
    QObject::connect(&backup, &BackupManager::libraryReplaced, &books, [&] {
        loans.reload();
        achievements.reload();
        books.reload();
        statistics.refresh();
    });
}
