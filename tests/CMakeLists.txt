# Every test runs with a home folder of its own inside the build, so no test
# can reach a real person's settings, files or session, or an account or the
# network.
set(TEST_HOME "${CMAKE_CURRENT_BINARY_DIR}/home")
file(MAKE_DIRECTORY "${TEST_HOME}/runtime")
file(CHMOD "${TEST_HOME}/runtime" DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
set(TEST_ENVIRONMENT
    "HOME=${TEST_HOME}"
    "XDG_CONFIG_HOME=${TEST_HOME}/.config"
    "XDG_DATA_HOME=${TEST_HOME}/.local/share"
    "XDG_STATE_HOME=${TEST_HOME}/.local/state"
    "XDG_CACHE_HOME=${TEST_HOME}/.cache"
    "XDG_RUNTIME_DIR=${TEST_HOME}/runtime"
    # One named 1280 by 800 screen, as a tablet's.
    "QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_CURRENT_SOURCE_DIR}/offscreen-screen.json"
    "DBUS_SESSION_BUS_ADDRESS=disabled:"
    "SPLIT_ROCK_TEST_HOME=${TEST_HOME}"
)

function(split_rock_test name)
    add_executable(${name} ${name}.cpp ${ARGN})
    target_link_libraries(${name} PRIVATE splitrock_core Qt6::Test)
    target_compile_definitions(${name} PRIVATE
        FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        GUIDE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/guide-fixtures"
        PROJECT_DIR="${PROJECT_SOURCE_DIR}")
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "${TEST_ENVIRONMENT}" TIMEOUT 120)
endfunction()

split_rock_test(test_answer_text)
split_rock_test(test_change)
split_rock_test(test_update)
split_rock_test(test_chores)
# Core's repairs: every program they run is a stand-in.
split_rock_test(test_repair)
split_rock_test(test_pc_check)
split_rock_test(test_notebook)
split_rock_test(test_guide)

# Ask on this computer: the front desk, the model's download and the skills,
# against a pretend model server.
split_rock_test(test_desk PretendModel.h)
target_link_libraries(test_desk PRIVATE splitrock_ask)
split_rock_test(test_local_model)
target_link_libraries(test_local_model PRIVATE splitrock_ask)
split_rock_test(test_skills)
target_link_libraries(test_skills PRIVATE splitrock_ask)

# Codex, for the bigger questions: its protocol, its window's conversation and
# the fence, against the pretend assistant only, so no test reaches an account
# or the network.
add_executable(split-rock-pretend-assistant ${PROJECT_SOURCE_DIR}/src/pretend/main.cpp)
target_link_libraries(split-rock-pretend-assistant PRIVATE Qt6::Core)
foreach(name test_protocol test_codex)
    split_rock_test(${name} PretendFixture.h)
    target_link_libraries(${name} PRIVATE splitrock_codex)
    target_compile_definitions(${name} PRIVATE
        PRETEND_PROGRAM="$<TARGET_FILE:split-rock-pretend-assistant>"
        SCRIPTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/pretend-scripts"
        TOOLS_ADAPTER="$<TARGET_FILE:split-rock-tools-mcp>")
    add_dependencies(${name} split-rock-pretend-assistant split-rock-tools-mcp)
endforeach()
split_rock_test(test_codex_window PretendFixture.h)
target_link_libraries(test_codex_window PRIVATE splitrock_codex Qt6::Gui Qt6::Quick)
splitrock_topbar(test_codex_window)
target_compile_definitions(test_codex_window PRIVATE
    PRETEND_PROGRAM="$<TARGET_FILE:split-rock-pretend-assistant>"
    SCRIPTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/pretend-scripts")
add_dependencies(test_codex_window split-rock-pretend-assistant)
qt_add_resources(test_codex_window "codex_window_for_test"
    PREFIX "/"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES
        ${PROJECT_SOURCE_DIR}/qml/CodexWindow.qml
        ${PROJECT_SOURCE_DIR}/qml/Theme.qml
        ${PROJECT_SOURCE_DIR}/qml/KeyLine.qml
        ${PROJECT_SOURCE_DIR}/qml/Icon.qml
        ${PROJECT_SOURCE_DIR}/qml/Icons.js
        ${PROJECT_SOURCE_DIR}/qml/Pill.qml
        ${PROJECT_SOURCE_DIR}/qml/KeyLine.qml
        ${PROJECT_SOURCE_DIR}/qml/Fold.qml
        ${PROJECT_SOURCE_DIR}/qml/CardFrame.qml
        ${PROJECT_SOURCE_DIR}/qml/CardHead.qml
        ${PROJECT_SOURCE_DIR}/qml/CardRow.qml
        ${PROJECT_SOURCE_DIR}/qml/WheelScroll.qml
        ${PROJECT_SOURCE_DIR}/qml/WindowBar.qml
        ${PROJECT_SOURCE_DIR}/qml/HelperMenu.qml
)

# Core, the front desk: its judgement, when it speaks, its files and its bus
# interface, with looks and a clock of the test's own.
# On a bus of its own, so the bus interface is tested too.
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
add_executable(test_core test_core.cpp)
target_link_libraries(test_core PRIVATE splitrock_core_watch Qt6::DBus Qt6::Test)
target_compile_definitions(test_core PRIVATE PROJECT_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME test_core COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_core>)
set(TEST_CORE_ENVIRONMENT ${TEST_ENVIRONMENT})
list(FILTER TEST_CORE_ENVIRONMENT EXCLUDE REGEX "^DBUS_SESSION_BUS_ADDRESS=")
set_tests_properties(test_core PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 60)
# A second start handing over to the one running, or to one that is ending.
add_executable(test_entry test_entry.cpp ${PROJECT_SOURCE_DIR}/src/desktop/Entry.h)
target_include_directories(test_entry PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(test_entry PRIVATE Qt6::DBus Qt6::Test)
add_test(NAME test_entry COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_entry>)
set_tests_properties(test_entry PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 60)
add_executable(test_ask test_ask.cpp PretendModel.h NotesStandIn.h)
target_link_libraries(test_ask PRIVATE splitrock_ask splitrock_broker Qt6::Test)
target_compile_definitions(test_ask PRIVATE PROJECT_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME test_ask COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_ask>)
set_tests_properties(test_ask PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 60)

# The model lent to Mail, on the same kind of bus.
add_executable(test_reading test_reading.cpp)
target_link_libraries(test_reading PRIVATE splitrock_reading Qt6::Test)
target_compile_definitions(test_reading PRIVATE PROJECT_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME test_reading COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_reading>)
set_tests_properties(test_reading PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 60)
# The Health check's Battery row, against a power supply folder of its own and
# a stand-in UPower on a bus of its own.
add_executable(test_battery test_battery.cpp)
target_link_libraries(test_battery PRIVATE splitrock_core Qt6::DBus Qt6::Test)
add_test(NAME test_battery COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_battery>)
set_tests_properties(test_battery PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 60)

# The Helpers' window and its cards.
split_rock_test(test_sheet)
# Every Helper in every state, one after another.
# A home of its own: what it marks as seen is not test_chores' to find.
set(TEST_SHEET_HOME "${TEST_HOME}/sheet")
file(MAKE_DIRECTORY "${TEST_SHEET_HOME}/runtime")
file(CHMOD "${TEST_SHEET_HOME}/runtime" DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
string(REPLACE "${TEST_HOME}" "${TEST_SHEET_HOME}" TEST_SHEET_ENVIRONMENT "${TEST_ENVIRONMENT}")
set_tests_properties(test_sheet PROPERTIES ENVIRONMENT "${TEST_SHEET_ENVIRONMENT}" TIMEOUT 240)
target_sources(test_sheet PRIVATE ${PROJECT_SOURCE_DIR}/src/desktop/AppIcons.cpp)
target_link_libraries(test_sheet PRIVATE Qt6::Gui Qt6::Quick)
splitrock_topbar(test_sheet)
goodinput_scene(test_sheet)
target_include_directories(test_sheet PRIVATE ${PROJECT_SOURCE_DIR}/scene)
qt_add_resources(test_sheet "sheet_for_test"
    PREFIX "/"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES
        ${PROJECT_SOURCE_DIR}/qml/ActionWindow.qml
        ${PROJECT_SOURCE_DIR}/qml/Theme.qml
        ${PROJECT_SOURCE_DIR}/qml/KeyLine.qml
        ${PROJECT_SOURCE_DIR}/qml/Icon.qml
        ${PROJECT_SOURCE_DIR}/qml/Icons.js
        ${PROJECT_SOURCE_DIR}/assets/mark.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/backup.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/bring.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/changes.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/fix.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/health.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/install.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/pc.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/porch.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/protector.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/report.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/restore.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/space.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/tidy.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/yours.svg
        ${PROJECT_SOURCE_DIR}/qml/Pill.qml
        ${PROJECT_SOURCE_DIR}/qml/KeyLine.qml
        ${PROJECT_SOURCE_DIR}/qml/Fold.qml
        ${PROJECT_SOURCE_DIR}/qml/UpdateCard.qml
        ${PROJECT_SOURCE_DIR}/qml/CardFrame.qml
        ${PROJECT_SOURCE_DIR}/qml/CardHead.qml
        ${PROJECT_SOURCE_DIR}/qml/CardNote.qml
        ${PROJECT_SOURCE_DIR}/qml/CardProgress.qml
        ${PROJECT_SOURCE_DIR}/qml/CardRow.qml
        ${PROJECT_SOURCE_DIR}/qml/RestorePointChoice.qml
        ${PROJECT_SOURCE_DIR}/qml/SpaceCard.qml
        ${PROJECT_SOURCE_DIR}/qml/TidyCard.qml
        ${PROJECT_SOURCE_DIR}/qml/BringCard.qml
        ${PROJECT_SOURCE_DIR}/qml/BackupCard.qml
        ${PROJECT_SOURCE_DIR}/qml/BackupPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/TileRow.qml
        ${PROJECT_SOURCE_DIR}/qml/KeyFace.qml
        ${PROJECT_SOURCE_DIR}/qml/InstallCard.qml
        ${PROJECT_SOURCE_DIR}/qml/RestoreCard.qml
        ${PROJECT_SOURCE_DIR}/qml/HealthCard.qml
        ${PROJECT_SOURCE_DIR}/qml/FixCard.qml
        ${PROJECT_SOURCE_DIR}/qml/ProtectorCard.qml
        ${PROJECT_SOURCE_DIR}/qml/PcCheckCard.qml
        ${PROJECT_SOURCE_DIR}/qml/HelperPage.qml
        ${PROJECT_SOURCE_DIR}/qml/ScenePicture.qml
        ${PROJECT_SOURCE_DIR}/qml/SceneLayer.qml
        ${PROJECT_SOURCE_DIR}/qml/ReportPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/ReportCard.qml
        ${PROJECT_SOURCE_DIR}/qml/Tile.qml
        ${PROJECT_SOURCE_DIR}/qml/PartRow.qml
        ${PROJECT_SOURCE_DIR}/qml/ChangesCard.qml
        ${PROJECT_SOURCE_DIR}/qml/WheelScroll.qml
        ${PROJECT_SOURCE_DIR}/qml/Amounts.js
        ${PROJECT_SOURCE_DIR}/qml/AppPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/AppsPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/BringPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/ChangesPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/FactTile.qml
        ${PROJECT_SOURCE_DIR}/qml/Flies.qml
        ${PROJECT_SOURCE_DIR}/qml/GridCell.qml
        ${PROJECT_SOURCE_DIR}/qml/HealthPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/FixPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/InstallPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/LogTile.qml
        ${PROJECT_SOURCE_DIR}/qml/LookingTile.qml
        ${PROJECT_SOURCE_DIR}/qml/NoteTile.qml
        ${PROJECT_SOURCE_DIR}/qml/PcPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/ProtectorPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/RestorePicture.qml
        ${PROJECT_SOURCE_DIR}/qml/SpacePicture.qml
        ${PROJECT_SOURCE_DIR}/qml/StepTile.qml
        ${PROJECT_SOURCE_DIR}/qml/TidyPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/TileGrid.qml
        ${PROJECT_SOURCE_DIR}/qml/GuardTile.qml
        ${PROJECT_SOURCE_DIR}/qml/PhotoTile.qml
        ${PROJECT_SOURCE_DIR}/qml/Motion.js
        ${PROJECT_SOURCE_DIR}/qml/Porch.qml
        ${PROJECT_SOURCE_DIR}/qml/PorchArt.js
        ${PROJECT_SOURCE_DIR}/qml/WindowBar.qml
        ${PROJECT_SOURCE_DIR}/qml/HelperMenu.qml
)

# What changed's ways back on the real desktop: it changes the person's own
# settings and puts them back, so it is built only when asked for and never
# run by ctest (tests/live_putback.cpp).
if(SPLIT_ROCK_LIVE_TESTS)
    add_executable(live_putback live_putback.cpp)
    target_link_libraries(live_putback PRIVATE splitrock_core Qt6::Test)
    target_compile_definitions(live_putback PRIVATE SPLIT_ROCK_PROGRAM="$<TARGET_FILE:split-rock>")
    add_dependencies(live_putback split-rock)
endif()

# The broker, for the Good Input apps: sorting against a pretend model server,
# drafts and the clerk against the pretend assistant, on a bus of its own.
add_executable(test_broker test_broker.cpp PretendModel.h)
target_link_libraries(test_broker PRIVATE splitrock_broker Qt6::Test)
target_compile_definitions(test_broker PRIVATE
    PRETEND_PROGRAM="$<TARGET_FILE:split-rock-pretend-assistant>"
    SCRIPTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/pretend-scripts")
add_dependencies(test_broker split-rock-pretend-assistant)
add_test(NAME test_broker COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_broker>)
set_tests_properties(test_broker PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 60)

# The apps' tools through the broker, against a stand-in Notes on a bus of its
# own.
add_executable(test_tools test_tools.cpp NotesStandIn.h)
target_link_libraries(test_tools PRIVATE splitrock_broker Qt6::Test)
target_compile_definitions(test_tools PRIVATE FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME test_tools COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_tools>)
set_tests_properties(test_tools PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 60)

# Split Rock Settings, against Ask on a bus of the test's own.
add_executable(test_settings_window test_settings_window.cpp)
target_link_libraries(test_settings_window PRIVATE splitrock_ask splitrock_settings Qt6::Gui Qt6::Quick Qt6::Test)
splitrock_topbar(test_settings_window)
qt_add_resources(test_settings_window "settings_window_for_test"
    PREFIX "/"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES
        ${PROJECT_SOURCE_DIR}/qml/SettingsWindow.qml
        ${PROJECT_SOURCE_DIR}/qml/Theme.qml
        ${PROJECT_SOURCE_DIR}/qml/KeyLine.qml
        ${PROJECT_SOURCE_DIR}/qml/Icon.qml
        ${PROJECT_SOURCE_DIR}/qml/Icons.js
        ${PROJECT_SOURCE_DIR}/qml/Pill.qml
        ${PROJECT_SOURCE_DIR}/qml/WheelScroll.qml
        ${PROJECT_SOURCE_DIR}/qml/WindowBar.qml
        ${PROJECT_SOURCE_DIR}/qml/HelperMenu.qml
)
add_test(NAME test_settings_window COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_settings_window>)
set_tests_properties(test_settings_window PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 60)

# The register and Protector: the service run as its own program on a bus of
# the test's own, with a stand-in polkit and split-rock-admin, and each of
# Protector's rules against files of the test's own.
add_executable(test_register test_register.cpp)
target_link_libraries(test_register PRIVATE splitrock_register splitrock_core Qt6::DBus Qt6::Test)
target_compile_definitions(test_register PRIVATE PROJECT_DIR="${PROJECT_SOURCE_DIR}"
    REGISTER_PROGRAM="$<TARGET_FILE:split-rock-register>")
add_dependencies(test_register split-rock-register)
add_test(NAME test_register COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_register>)
set_tests_properties(test_register PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 120)

# Remote login's switch in split-rock-admin, against a stand-in SSH server and
# firewall.
add_test(NAME test_remote_login COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/test_remote_login.sh)
set_tests_properties(test_remote_login PROPERTIES TIMEOUT 60)
# Marking a network as home (inputOS): the list and NetworkManager's script.
add_test(NAME test_home_network COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/test_home_network.sh)
set_tests_properties(test_home_network PROPERTIES TIMEOUT 60)

# The Helpers' pictures: amounts to scale, the day outside, and what they cost.
split_rock_test(test_scene)
target_link_libraries(test_scene PRIVATE Qt6::Gui Qt6::Quick)
goodinput_scene(test_scene)
target_include_directories(test_scene PRIVATE ${PROJECT_SOURCE_DIR}/scene)
qt_add_resources(test_scene "scene_for_test"
    PREFIX "/"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES
        ${PROJECT_SOURCE_DIR}/qml/Amounts.js
        ${PROJECT_SOURCE_DIR}/assets/scenes/porch.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/space.svg
        ${PROJECT_SOURCE_DIR}/assets/scenes/yours.svg
        ${PROJECT_SOURCE_DIR}/qml/AppPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/AppsPicture.qml
        ${PROJECT_SOURCE_DIR}/qml/Icon.qml
        ${PROJECT_SOURCE_DIR}/qml/Icons.js
        ${PROJECT_SOURCE_DIR}/qml/ScenePicture.qml
        ${PROJECT_SOURCE_DIR}/qml/SceneLayer.qml
        ${PROJECT_SOURCE_DIR}/qml/SpacePicture.qml
        ${PROJECT_SOURCE_DIR}/qml/Flies.qml
        ${PROJECT_SOURCE_DIR}/qml/Motion.js
        ${PROJECT_SOURCE_DIR}/qml/Porch.qml
        ${PROJECT_SOURCE_DIR}/qml/PorchArt.js
)

# Core's jobs: the loop, the yes, and each change with its way back in a home
# folder of the test's own.
add_executable(test_agent test_agent.cpp)
target_link_libraries(test_agent PRIVATE splitrock_agent Qt6::Test)
target_compile_definitions(test_agent PRIVATE PROJECT_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME test_agent COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_agent>)
set_tests_properties(test_agent PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 120)

# Ask Core's window, off screen, against Ask's program on a bus of the test's
# own with a scripted engine and a pretend computer.
add_executable(test_ask_window test_ask_window.cpp)
target_link_libraries(test_ask_window PRIVATE splitrock_agent splitrock_asking Qt6::Gui Qt6::Quick Qt6::Test)
target_compile_definitions(test_ask_window PRIVATE PROJECT_DIR="${PROJECT_SOURCE_DIR}")
splitrock_topbar(test_ask_window)
qt_add_resources(test_ask_window "ask_window_for_test"
    PREFIX "/"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES
        ${PROJECT_SOURCE_DIR}/qml/AskWindow.qml
        ${PROJECT_SOURCE_DIR}/qml/Theme.qml
        ${PROJECT_SOURCE_DIR}/qml/Icon.qml
        ${PROJECT_SOURCE_DIR}/qml/Icons.js
        ${PROJECT_SOURCE_DIR}/qml/Pill.qml
        ${PROJECT_SOURCE_DIR}/qml/Fold.qml
        ${PROJECT_SOURCE_DIR}/qml/KeyLine.qml
        ${PROJECT_SOURCE_DIR}/qml/CardFrame.qml
        ${PROJECT_SOURCE_DIR}/qml/CardHead.qml
        ${PROJECT_SOURCE_DIR}/qml/CardNote.qml
        ${PROJECT_SOURCE_DIR}/qml/CardProgress.qml
        ${PROJECT_SOURCE_DIR}/qml/CardRow.qml
        ${PROJECT_SOURCE_DIR}/qml/WheelScroll.qml
        ${PROJECT_SOURCE_DIR}/qml/WindowBar.qml
        ${PROJECT_SOURCE_DIR}/qml/HelperMenu.qml
)
add_test(NAME test_ask_window COMMAND ${DBUS_RUN_SESSION}
    --config-file=${CMAKE_CURRENT_SOURCE_DIR}/bus/private-bus.conf -- $<TARGET_FILE:test_ask_window>)
set_tests_properties(test_ask_window PROPERTIES ENVIRONMENT "${TEST_CORE_ENVIRONMENT}" TIMEOUT 60)
