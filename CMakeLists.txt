cmake_minimum_required(VERSION 3.22)

project(split_rock VERSION 1.1.0 LANGUAGES CXX)

# Split Rock needs only Qt.
find_package(Qt6 6.4 REQUIRED COMPONENTS Core DBus Gui Network Quick Test)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)

# The Helpers and what they write in, without a window, so the tests can drive
# all of it.
# The copies Core keeps of the desktop's settings, and what changed in them,
# which What changed reads (src/settings/SettingsHistory.h).
add_library(splitrock_settings STATIC src/settings/SettingsHistory.cpp src/settings/AskSettings.cpp
    src/settings/SettingsFile.cpp src/settings/StartFiles.cpp)
target_include_directories(splitrock_settings PUBLIC src)
target_link_libraries(splitrock_settings PUBLIC Qt6::Core Qt6::DBus)
target_compile_options(splitrock_settings PRIVATE -Wall -Wextra)

add_library(splitrock_core STATIC
    src/core/Backups.cpp
    src/app/Admin.cpp
    src/app/Appearance.cpp
    src/app/AnswerText.cpp
    src/app/Battery.cpp
    src/app/Change.cpp
    src/app/ChangeRunner.cpp
    src/app/Helpers.cpp
    src/app/NeverWritten.cpp
    src/app/Notebook.cpp
    src/app/SystemUpdate.cpp
    src/app/Chore.cpp
    src/app/SpaceCleanup.cpp
    src/app/PackageNames.cpp
    src/app/TidyUp.cpp
    src/app/BringOver.cpp
    src/app/Backup.cpp
    src/app/AppInstall.cpp
    src/app/RestorePoints.cpp
    src/app/RecentChanges.cpp
    src/app/SettingRows.cpp
    src/app/HealthCheck.cpp
    src/app/FixProblem.cpp
    src/app/PcCheck.cpp
    src/app/ProblemReport.cpp
    src/app/ProtectorHelper.cpp
    src/guide/GuideLibrary.cpp
    src/app/Product.cpp
    src/repair/Repairs.cpp
)
target_include_directories(splitrock_core PUBLIC src)
target_link_libraries(splitrock_core PUBLIC Qt6::Core Qt6::Network splitrock_settings)
target_compile_options(splitrock_core PRIVATE -Wall -Wextra)
target_compile_definitions(splitrock_core PUBLIC PROJECT_VERSION="${PROJECT_VERSION}"
    # The only program Split Rock runs as the administrator.
    SPLIT_ROCK_ADMIN_HELPER="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-admin"
    # The repairs that need no administrator (docs/REPAIRS.md).
    SPLIT_ROCK_MEND="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-mend"
    # What the Bring your things card runs, as the person.
    SPLIT_ROCK_BRING="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-bring"
    # What the Backup card runs, as the person.
    SPLIT_ROCK_BACKUP="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-backup")
install(PROGRAMS src/admin/split-rock-admin DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
# Backs up to another drive and brings files back, as the person
# (docs/BACKUP.md). It needs restic.
install(PROGRAMS src/backup/split-rock-backup DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
# Its daily run, on for everyone; it does nothing until a backup is set up.
set(SPLIT_ROCK_BACKUP_PROGRAM "${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-backup")
configure_file(data/split-rock-backup.service.in ${CMAKE_CURRENT_BINARY_DIR}/data/split-rock-backup.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/split-rock-backup.service data/split-rock-backup.timer
    DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/data/wants)
file(CREATE_LINK ../split-rock-backup.timer ${CMAKE_CURRENT_BINARY_DIR}/data/wants/split-rock-backup.timer SYMBOLIC)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/wants/split-rock-backup.timer
    DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user/timers.target.wants)
# The repairs of everyday faults that need no administrator (docs/REPAIRS.md).
install(PROGRAMS src/repair/split-rock-mend DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
# Brings a person's files and setup over from another system, as the person
# (docs/BRING.md), for the Bring your things card.
install(PROGRAMS src/bring/split-rock-bring DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
# The Windows programs it knows, and what does their job here; from the
# Windows apps catalogue (docs/BRING.md).
install(FILES src/bring/windows-apps.json DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
# Lets an old drive be opened without writing its unfinished log to it. Rules
# are read from lib, wherever the libraries go.
install(FILES data/bring/90-split-rock-bring.rules DESTINATION lib/udev/rules.d)
# Its password prompt says what it is for, not the command line.
set(SPLIT_ROCK_ADMIN_PROGRAM "${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-admin")
configure_file(data/io.github.carlsonjm.splitrock.admin.policy.in
    ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.admin.policy @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.admin.policy
    DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)

qt_add_executable(split-rock src/main.cpp src/desktop/Entry.h src/desktop/AppIcons.cpp)
qt_add_resources(split-rock "sheet"
    PREFIX "/"
    FILES
        assets/mark.svg
        assets/scenes/backup.svg
        assets/scenes/bring.svg
        assets/scenes/changes.svg
        assets/scenes/fix.svg
        assets/scenes/health.svg
        assets/scenes/install.svg
        assets/scenes/pc.svg
        assets/scenes/porch.svg
        assets/scenes/protector.svg
        assets/scenes/report.svg
        assets/scenes/restore.svg
        assets/scenes/space.svg
        assets/scenes/tidy.svg
        assets/scenes/yours.svg
        qml/Theme.qml
        qml/Icon.qml
        qml/Icons.js
        qml/Pill.qml
        qml/KeyFace.qml
        qml/KeyLine.qml
        qml/Fold.qml
        qml/UpdateCard.qml
        qml/CardFrame.qml
        qml/CardHead.qml
        qml/CardNote.qml
        qml/CardProgress.qml
        qml/CardRow.qml
        qml/RestorePointChoice.qml
        qml/SpaceCard.qml
        qml/TidyCard.qml
        qml/BringCard.qml
        qml/BackupCard.qml
        qml/BackupPicture.qml
        qml/TileRow.qml
        qml/InstallCard.qml
        qml/RestoreCard.qml
        qml/HealthCard.qml
        qml/FixCard.qml
        qml/ProtectorCard.qml
        qml/PcCheckCard.qml
        qml/HelperPage.qml
        qml/ScenePicture.qml
        qml/SceneLayer.qml
        qml/ReportPicture.qml
        qml/ReportCard.qml
        qml/Tile.qml
        qml/PartRow.qml
        qml/ChangesCard.qml
        qml/ActionWindow.qml
        qml/AskWindow.qml
        qml/CodexWindow.qml
        qml/SettingsWindow.qml
        qml/WheelScroll.qml
        qml/WindowBar.qml
        qml/HelperMenu.qml
        qml/Amounts.js
        qml/Porch.qml
        qml/Motion.js
        qml/AppPicture.qml
        qml/AppsPicture.qml
        qml/BringPicture.qml
        qml/ChangesPicture.qml
        qml/FactTile.qml
        qml/Flies.qml
        qml/GridCell.qml
        qml/HealthPicture.qml
        qml/FixPicture.qml
        qml/InstallPicture.qml
        qml/LogTile.qml
        qml/LookingTile.qml
        qml/NoteTile.qml
        qml/PcPicture.qml
        qml/ProtectorPicture.qml
        qml/RestorePicture.qml
        qml/SpacePicture.qml
        qml/StepTile.qml
        qml/TidyPicture.qml
        qml/TileGrid.qml
        qml/GuardTile.qml
        qml/PhotoTile.qml
        qml/PorchArt.js
)
target_link_libraries(split-rock PRIVATE splitrock_core splitrock_codex splitrock_asking Qt6::DBus Qt6::Gui Qt6::Quick)
# The windows' own bar, the same folder in every Good Input app
# (topbar/README.md), and the icon it shows.
include(topbar/topbar.cmake)
function(splitrock_topbar target)
    goodinput_topbar(${target})
    qt_add_resources(${target} topbar_icon PREFIX /goodinput
        BASE ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/data
        FILES ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/data/io.github.carlsonjm.SplitRock.svg)
endfunction()
splitrock_topbar(split-rock)
# The lake shore the Helpers' pictures look out on (scene/README.md).
include(scene/scene.cmake)
goodinput_scene(split-rock)

# The developer install (install.sh), for every account on this computer: the
# program, its desktop file, its icon, and the guide and the tour. Milestone 3
# replaces this with a package.
set(SPLIT_ROCK_PROGRAM "${CMAKE_INSTALL_FULL_BINDIR}/split-rock")
configure_file(data/io.github.carlsonjm.SplitRock.desktop.in
    ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.SplitRock.desktop @ONLY)
# Split Rock Settings, in the app launcher by its name.
configure_file(data/io.github.carlsonjm.SplitRock.Settings.desktop.in
    ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.SplitRock.Settings.desktop @ONLY)

install(TARGETS split-rock RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.SplitRock.desktop
    ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.SplitRock.Settings.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/io.github.carlsonjm.SplitRock.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(DIRECTORY guide/plasma DESTINATION ${CMAKE_INSTALL_DATADIR}/split-rock/guide)
install(DIRECTORY tour/plasma DESTINATION ${CMAKE_INSTALL_DATADIR}/split-rock/tour)

# Core, the front desk: a background program with no window that looks at the
# computer and tells the desktop's surfaces (docs/CORE.md). It needs only Qt's
# core and the bus.
add_library(splitrock_core_watch STATIC
    src/core/Attention.cpp
    src/core/Automations.cpp
    src/core/Backups.cpp
    src/core/Core.cpp
    src/core/CoreEyes.cpp
    src/core/CoreLayouts.cpp
    src/core/CoreService.cpp
    src/core/Devices.cpp
    src/core/Health.cpp
    src/core/Layouts.cpp
    src/core/Memory.cpp
    src/core/ProtectorWatch.cpp
    src/core/NetworkFolder.cpp
    src/core/Storage.cpp
    src/core/Updates.cpp
    src/core/Windows.cpp
    src/core/SavedThings.cpp
    src/core/Trial.cpp
    src/core/WorkspaceMemory.cpp
)
target_include_directories(splitrock_core_watch PUBLIC src)
target_link_libraries(splitrock_core_watch PUBLIC Qt6::Core Qt6::DBus splitrock_settings)
target_compile_options(splitrock_core_watch PRIVATE -Wall -Wextra)
qt_add_executable(split-rock-core src/core/main.cpp)
target_link_libraries(split-rock-core PRIVATE splitrock_core_watch)
target_compile_definitions(split-rock-core PRIVATE PROJECT_VERSION="${PROJECT_VERSION}"
    SPLIT_ROCK_INSTALLED_PROGRAM="${SPLIT_ROCK_PROGRAM}")
install(TARGETS split-rock-core RUNTIME DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
set(SPLIT_ROCK_CORE_PROGRAM "${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-core")
configure_file(data/io.github.carlsonjm.splitrock.Core.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Core.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Core.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
# Where systemd runs the person's services, Core runs as one tied to the
# signed-in desktop, however it was started, so signing out stops it.
configure_file(data/split-rock-core.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/data/split-rock-core.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/split-rock-core.service
    DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user)
# Core starts at sign-in, so it looks on its schedule whether or not anything
# has asked it yet.
configure_file(data/io.github.carlsonjm.splitrock.Core-autostart.desktop.in
    ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Core-autostart.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Core-autostart.desktop
    DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/autostart RENAME io.github.carlsonjm.splitrock.Core.desktop)

# Ask on this computer (docs/ASK.md): the front desk in front of the model on
# this computer, a program of its own beside Core, which never calls a model.
add_library(splitrock_ask STATIC
    src/ask/Ask.cpp
    src/ask/AskService.cpp
    src/ask/Engine.cpp
    src/ask/LocalModel.cpp
    src/desk/FrontDesk.cpp
    src/desk/Gate.cpp
    src/desk/Model.cpp
    src/guide/SkillShelf.cpp
)
target_include_directories(splitrock_ask PUBLIC src)
target_link_libraries(splitrock_ask PUBLIC splitrock_core splitrock_codex Qt6::Core Qt6::DBus Qt6::Network)
target_compile_options(splitrock_ask PRIVATE -Wall -Wextra)
# Core's jobs (docs/AGENT.md): what the person asks for, planned by the model,
# and made only after their yes. In Ask's program, beside the one engine.
add_library(splitrock_agent STATIC
    src/agent/Agent.cpp
    src/agent/AgentService.cpp
    src/agent/Changes.cpp
    src/agent/Job.cpp
    src/agent/Loop.cpp
    src/agent/ThisComputer.cpp
    src/agent/ToolList.cpp
)
target_include_directories(splitrock_agent PUBLIC src)
target_link_libraries(splitrock_agent PUBLIC splitrock_ask splitrock_core splitrock_tools Qt6::Core Qt6::DBus Qt6::Network)
target_compile_options(splitrock_agent PRIVATE -Wall -Wextra)
qt_add_resources(splitrock_agent agent_tools PREFIX /agent BASE src/agent FILES src/agent/tools.json)
# The window's side of a job, over the bus: it holds no model and no hands.
add_library(splitrock_asking STATIC src/agent/Client.cpp)
target_include_directories(splitrock_asking PUBLIC src)
target_link_libraries(splitrock_asking PUBLIC splitrock_tools Qt6::Core Qt6::DBus)
target_compile_options(splitrock_asking PRIVATE -Wall -Wextra)
# The model lent to Mail, for looking through its trash (docs/READING.md).
add_library(splitrock_reading STATIC src/reading/Reading.cpp)
target_include_directories(splitrock_reading PUBLIC src)
target_link_libraries(splitrock_reading PUBLIC splitrock_ask Qt6::Core Qt6::DBus Qt6::Network)
target_compile_options(splitrock_reading PRIVATE -Wall -Wextra)
qt_add_executable(split-rock-ask src/ask/main.cpp src/agent/Trial.cpp)
target_link_libraries(split-rock-ask PRIVATE splitrock_ask splitrock_agent splitrock_reading)
target_compile_definitions(split-rock-ask PRIVATE
    # Where Shuffle's own build of llama.cpp puts llama-server.
    SPLIT_ROCK_ENGINE_DIR="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/engine"
    SPLIT_ROCK_INSTALLED_MODELS="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/models.json"
    SPLIT_ROCK_INSTALLED_MEANING="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/meaning.json"
    # The program that opens Ask Codex.
    SPLIT_ROCK_INSTALLED_PROGRAM="${CMAKE_INSTALL_FULL_BINDIR}/split-rock")
install(TARGETS split-rock-ask RUNTIME DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
# The models it may download, beside the program in a build and installed
# beside it otherwise, with the licence of the model the person downloads.
configure_file(data/models.json ${CMAKE_CURRENT_BINARY_DIR}/models.json COPYONLY)
configure_file(data/meaning.json ${CMAKE_CURRENT_BINARY_DIR}/meaning.json COPYONLY)
install(FILES data/models.json data/meaning.json DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
install(FILES data/licences/Apache-2.0.txt DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock/licences)
install(DIRECTORY skills/plasma DESTINATION ${CMAKE_INSTALL_DATADIR}/split-rock/skills USE_SOURCE_PERMISSIONS)
set(SPLIT_ROCK_ASK_PROGRAM "${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-ask")
configure_file(data/io.github.carlsonjm.splitrock.Ask.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Ask.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Ask.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)

# The broker (docs/BROKER.md): the models, for the Good Input apps that ask, a
# program of its own beside Core and Ask.
add_library(splitrock_broker STATIC
    src/broker/Broker.cpp
    src/broker/BrokerService.cpp
    src/broker/CodexTask.cpp
    src/broker/Toolbox.cpp
)
target_include_directories(splitrock_broker PUBLIC src)
target_link_libraries(splitrock_broker PUBLIC splitrock_ask splitrock_codex Qt6::Core Qt6::DBus Qt6::Network)
target_compile_options(splitrock_broker PRIVATE -Wall -Wextra)
qt_add_executable(split-rock-broker src/broker/main.cpp)
target_link_libraries(split-rock-broker PRIVATE splitrock_broker)
target_compile_definitions(split-rock-broker PRIVATE
    SPLIT_ROCK_ENGINE_DIR="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/engine"
    SPLIT_ROCK_INSTALLED_MODELS="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/models.json")
install(TARGETS split-rock-broker RUNTIME DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
set(SPLIT_ROCK_BROKER_PROGRAM "${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-broker")
configure_file(data/io.github.carlsonjm.splitrock.Broker.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Broker.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Broker.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)

# The apps' tools (docs/BROKER.md § Tools): the files the apps describe them in,
# and the checks each call passes, for the broker, Ask and Codex alike.
add_library(splitrock_tools STATIC src/tools/Capabilities.cpp)
target_include_directories(splitrock_tools PUBLIC src)
target_link_libraries(splitrock_tools PUBLIC Qt6::Core Qt6::DBus)
target_compile_options(splitrock_tools PRIVATE -Wall -Wextra)

# Codex, for the bigger questions (docs/ASK.md, Codex): its Agent Client
# Protocol client, and the conversation in its own window, in the fence Ask's
# engine runs in.
add_library(splitrock_codex STATIC
    src/acp/Client.cpp
    src/acp/Connection.cpp
    src/acp/Protocol.cpp
    src/ask/Fence.cpp
    src/codex/Agent.cpp
    src/codex/Chat.cpp
    src/codex/ToolDoor.cpp
)
target_include_directories(splitrock_codex PUBLIC src)
target_link_libraries(splitrock_codex PUBLIC splitrock_core splitrock_tools Qt6::Core Qt6::DBus Qt6::Network)
target_compile_options(splitrock_codex PRIVATE -Wall -Wextra)
target_compile_definitions(splitrock_codex PUBLIC
    # Where Shuffle's own copy of Codex's adapter is installed.
    SPLIT_ROCK_CODEX_DIR="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/codex"
    # The apps' tools' server, which Codex runs in its fence.
    SPLIT_ROCK_TOOLS_ADAPTER="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-tools-mcp")
# The apps' tools for Codex (docs/BROKER.md § Codex): a tool server that only
# forwards, from inside the fence to the door Split Rock holds outside it.
qt_add_executable(split-rock-tools-mcp src/mcp/main.cpp)
target_link_libraries(split-rock-tools-mcp PRIVATE Qt6::Core Qt6::Network)
target_compile_options(split-rock-tools-mcp PRIVATE -Wall -Wextra)
install(TARGETS split-rock-tools-mcp RUNTIME DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)

# The register: the system service that changes the system for the Helpers,
# before anyone signs in, keeps the record and holds Protector
# (docs/REGISTER.md). A library, so the tests can drive it on a bus of their
# own, and the program, which is also the Helpers' client.
add_library(splitrock_register STATIC
    src/register/Authority.cpp
    src/register/HomeCopies.cpp
    src/register/Upkeep.cpp
    src/register/Jobs.cpp
    src/register/Protector.cpp
    src/register/Quarantine.cpp
    src/register/Record.cpp
    src/register/Register.cpp
    src/register/Senses.cpp
)
target_include_directories(splitrock_register PUBLIC src)
target_link_libraries(splitrock_register PUBLIC Qt6::Core Qt6::DBus)
target_compile_options(splitrock_register PRIVATE -Wall -Wextra)
target_compile_definitions(splitrock_register PRIVATE
    SPLIT_ROCK_BRING="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-bring")
qt_add_executable(split-rock-register src/register/main.cpp)
target_link_libraries(split-rock-register PRIVATE splitrock_register)
target_compile_definitions(split-rock-register PRIVATE
    SPLIT_ROCK_ADMIN_HELPER="${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-admin"
    SPLIT_ROCK_DATA="${CMAKE_INSTALL_FULL_DATADIR}/split-rock")
target_compile_options(split-rock-register PRIVATE -Wall -Wextra)
install(TARGETS split-rock-register RUNTIME DESTINATION ${CMAKE_INSTALL_LIBDIR}/split-rock)
set(SPLIT_ROCK_REGISTER_PROGRAM "${CMAKE_INSTALL_FULL_LIBDIR}/split-rock/split-rock-register")
foreach(file split-rock-register.service io.github.carlsonjm.splitrock.Register.service
        io.github.carlsonjm.splitrock.Register.conf io.github.carlsonjm.splitrock.protector.policy)
    configure_file(data/${file}.in ${CMAKE_CURRENT_BINARY_DIR}/data/${file} @ONLY)
endforeach()
# A system service, started with the computer.
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/split-rock-register.service
    DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/system)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Register.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system-services)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.Register.conf
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system.d)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/data/io.github.carlsonjm.splitrock.protector.policy
    DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
# Protector's system tightening, inactive until switched on: a link from
# /etc/sysctl.d and /etc/modprobe.d (docs/REGISTER.md § Protector).
install(FILES data/protector/60-split-rock-protector-sysctl.conf
    DESTINATION ${CMAKE_INSTALL_DATADIR}/split-rock/protector RENAME sysctl.conf)
install(FILES data/protector/60-split-rock-protector-modprobe.conf
    DESTINATION ${CMAKE_INSTALL_DATADIR}/split-rock/protector RENAME modprobe.conf)
install(FILES data/protector/60-split-rock-protector.rules
    DESTINATION ${CMAKE_INSTALL_DATADIR}/split-rock/protector)
target_compile_definitions(splitrock_core PUBLIC
    SPLIT_ROCK_REGISTER_PROGRAM="${SPLIT_ROCK_REGISTER_PROGRAM}")

# A package build leaves the tests out.
option(BUILD_TESTING "Build the tests" ON)
option(SPLIT_ROCK_LIVE_TESTS "Build the checks that change the signed-in person's settings, run by hand" OFF)
if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
