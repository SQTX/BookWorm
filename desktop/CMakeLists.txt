cmake_minimum_required(VERSION 3.21)
project(BookWorm VERSION 2.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS
    Network
    Core
    Sql
    Qml
    Quick
    QuickControls2
    Widgets
    Charts
    ChartsQml
    # The achievement notification has a sound, and a sound needs a decoder.
    Multimedia
)

qt_standard_project_setup(REQUIRES 6.5)

# Set by tools/package-app.sh. A packaged bundle carries its own Qt and must not
# look for plugins outside itself; see BookWorm::Config::PACKAGED.
option(BOOKWORM_PACKAGED "Build for a self-contained application bundle" OFF)

# Set by tools/package-app.sh --public. The achievement sound stays out of what is
# handed to others until its origin is known; the notification is then silent.
option(BOOKWORM_PUBLIC "Build for handing to others" OFF)
if(NOT BOOKWORM_PUBLIC)
    set(ACHIEVEMENT_SOUND src/sound/achievement-unlocked.mp3)
endif()

# Theme singleton
set_source_files_properties(qml/theme/Theme.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE
)

qt_add_executable(BookWorm
    src/main.cpp
    src/database/databasemanager.h
    src/database/databasemanager.cpp
    src/database/library.h
    src/database/library.cpp
    src/database/nameorder.h
    src/database/nameorder.cpp
    src/database/transaction.h
    src/models/book.h
    src/models/book.cpp
    src/models/bookmodel.h
    src/models/bookmodel.cpp
    src/controllers/bookcontroller.h
    src/controllers/bookcontroller.cpp
    src/statistics/statisticsprovider.h
    src/statistics/statisticsprovider.cpp
    src/sync/keychain.h
    src/sync/keychain.cpp
    src/sync/syncrepository.h
    src/sync/syncrepository.cpp
    src/sync/syncmanager.h
    src/sync/syncmanager.cpp
    src/sync/firststart.h
    src/sync/apiclient.h
    src/sync/apiclient.cpp
    src/backup/backupmanager.h
    src/backup/backupmanager.cpp
    src/backup/followrestores.h
    src/backup/dumpimporter.h
    src/backup/dumpimporter.cpp
    src/achievements/achievementcatalog.h
    src/achievements/achievementcatalog.cpp
    src/achievements/achievementmanager.h
    src/achievements/achievementmanager.cpp
    src/loans/loanmanager.h
    src/loans/loanmanager.cpp
    src/catalog/catalogclient.h
    src/catalog/catalogclient.cpp
)

qt_add_qml_module(BookWorm
    URI BookWorm
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/theme/Theme.qml
        qml/theme/translations.js
        qml/logic/readingprogress.js
        qml/logic/backupreminder.js
        qml/logic/statistics.js
        qml/logic/bookform.js
        qml/logic/bookpage.js
        qml/logic/challenges.js
        qml/logic/series.js
        qml/logic/achievements.js
        qml/logic/booklookup.js
        qml/components/BookCard.qml
        qml/components/BookContextMenu.qml
        qml/components/BackupReminder.qml
        qml/components/WelcomeDialog.qml
        qml/components/UpdatePageDialog.qml
        qml/components/BookForm.qml
        qml/components/BookLookupBar.qml
        qml/components/GenrePicker.qml
        qml/components/BookDetails.qml
        qml/components/BookHero.qml
        qml/components/FactsPanel.qml
        qml/components/SessionBars.qml
        qml/components/BookNotesPanel.qml
        qml/components/AddNoteDialog.qml
        qml/components/MarkAsReadDialog.qml
        qml/components/BookListView.qml
        qml/components/BookTableView.qml
        qml/components/StatisticsView.qml
        qml/components/StatisticsOverview.qml
        qml/components/YearSummary.qml
        qml/components/LibraryShares.qml
        qml/components/StatisticsSummary.qml
        qml/components/StatisticsLists.qml
        qml/components/RankedBars.qml
        qml/components/StatisticsSessions.qml
        qml/components/ChallengesView.qml
        qml/components/SeriesView.qml
        qml/components/SeriesCard.qml
        qml/components/SeriesDialog.qml
        qml/components/ChallengeCard.qml
        qml/components/ChallengeDialog.qml
        qml/components/CoverTile.qml
        qml/components/SettingsDialog.qml
        qml/components/AchievementToast.qml
        qml/components/AchievementsView.qml
        qml/components/LoansView.qml
        qml/components/LoanDialog.qml
        qml/components/LoanCard.qml
        qml/components/AchievementCard.qml
        qml/components/common/PageScrollBar.qml
        qml/components/common/Panel.qml
        qml/components/common/FormField.qml
        qml/components/common/FormInput.qml
        qml/components/common/FormSelect.qml
        qml/components/common/FilterSelect.qml
        qml/components/common/SuggestInput.qml
        qml/components/common/WheelScroll.qml
        qml/components/common/SectionLabel.qml
        qml/components/common/AppButton.qml
        qml/components/common/AppDialog.qml
        qml/components/common/Chip.qml
        qml/components/common/IconButton.qml
        qml/components/common/PageHeader.qml
        qml/components/common/EmptyState.qml
        qml/components/common/Toast.qml
    RESOURCES
        src/img/png/main_icon.png
        src/img/png/main_icon_radius.png
        src/img/icons/library-view.svg
        src/img/icons/synchronize.svg
        src/img/icons/sheet-view.svg
        src/img/icons/stat-view.svg
        src/img/icons/settings.svg
        src/img/icons/export.svg
        src/img/icons/inport.svg
        src/img/icons/add-book.svg
        src/img/icons/star-full.svg
        src/img/icons/star-empty.svg
        src/img/icons/challenges.svg
        src/img/icons/book-cover.svg
        src/img/icons/calendar.svg
        src/img/icons/tags.svg
        src/img/icons/techbook.svg
        src/img/icons/audiobook.svg
        src/img/icons/audobook-support.svg
        src/img/icons/status-reading.svg
        src/img/icons/status-read.svg
        src/img/icons/status-planed.svg
        src/img/icons/status-abondoned.svg
        src/img/icons/achievements.svg
        src/img/icons/lending.svg
        src/img/icons/edit.svg
        src/img/icons/delete.svg
        # Achievement artwork and its sound. A file sitting on disk but missing
        # from this list is not in the qrc, and fails silently at runtime — so
        # every new achievement icon has to be added here as well as dropped in
        # the folder.
        src/img/achievements/placeholder.jpg
        src/img/achievements/library_10.png
        src/img/achievements/library_25.png
        src/img/achievements/library_50.png
        src/img/achievements/library_100.png
        src/img/achievements/library_250.png
        src/img/achievements/library_500.png
        src/img/achievements/library_1000.png
        src/img/achievements/read_1.png
        src/img/achievements/read_5.png
        src/img/achievements/read_10.png
        src/img/achievements/read_25.png
        src/img/achievements/read_50.png
        src/img/achievements/read_100.png
        src/img/achievements/read_250.png
        src/img/achievements/read_500.png
        src/img/achievements/read_1000.png
        src/img/achievements/read_10000.png
        ${ACHIEVEMENT_SOUND}
)

# Include directories so QML type registration can find headers
target_include_directories(BookWorm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/models
    ${CMAKE_CURRENT_SOURCE_DIR}/src/controllers
    ${CMAKE_CURRENT_SOURCE_DIR}/src/statistics
    ${CMAKE_CURRENT_SOURCE_DIR}/src/database
    ${CMAKE_CURRENT_SOURCE_DIR}/src/backup
    ${CMAKE_CURRENT_SOURCE_DIR}/src/sync
    ${CMAKE_CURRENT_SOURCE_DIR}/src/achievements
    ${CMAKE_CURRENT_SOURCE_DIR}/src/loans
    ${CMAKE_CURRENT_SOURCE_DIR}/src/catalog
)

if(APPLE)
    # Keychain: tokens must not sit in QSettings, which on macOS is a plist in
    # the user's Library.
    find_library(SECURITY_FRAMEWORK Security REQUIRED)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
endif()

if(BOOKWORM_PACKAGED)
    target_compile_definitions(BookWorm PRIVATE BOOKWORM_PACKAGED=1)
endif()

target_link_libraries(BookWorm PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Sql
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Widgets
    Qt6::Charts
    Qt6::ChartsQml
    Qt6::Multimedia
    $<$<BOOL:${APPLE}>:${SECURITY_FRAMEWORK}>
    $<$<BOOL:${APPLE}>:${COREFOUNDATION_FRAMEWORK}>
)

if(APPLE)
    set(MACOSX_ICON "${CMAKE_CURRENT_SOURCE_DIR}/src/img/BookWorm.icns")
    set_source_files_properties(${MACOSX_ICON} PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )
    target_sources(BookWorm PRIVATE ${MACOSX_ICON})

    set_target_properties(BookWorm PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_GUI_IDENTIFIER com.sqtx.bookworm
        MACOSX_BUNDLE_BUNDLE_NAME BookWorm
        MACOSX_BUNDLE_ICON_FILE BookWorm.icns
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    )

    # Re-sign the finished bundle, ad-hoc.
    #
    # The linker already emits a signature, but a minimal one: `codesign -dv`
    # reports it as "linker-signed", with the Info.plist not bound, no sealed
    # resources and no internal requirements. macOS uses a program's identity to
    # decide whether it may reuse a Keychain item it created earlier, and an
    # identity that thin gives it nothing durable to record — so the permission
    # panel returns on its own schedule, and with it the "Sign in required" that
    # sent the user back to Settings to retype a server password.
    #
    # `codesign --force --sign -` binds the identifier and seals the bundle,
    # which is the most a locally built application can offer without a real
    # signing certificate. It does not survive a rebuild — an ad-hoc identity is
    # a hash of the binary — so a rebuild still costs one re-authorisation.
    add_custom_command(TARGET BookWorm POST_BUILD
        COMMAND codesign --force --sign - --identifier com.sqtx.bookworm
                "$<TARGET_BUNDLE_DIR:BookWorm>"
        COMMENT "Signing the bundle ad-hoc so the Keychain can recognise it again"
        VERBATIM
    )
endif()
