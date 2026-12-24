# goodinput_topbar(<program> [<where>]): the window's own bar, for
#     import "qrc:/goodinput/topbar"
# or, given another place in the program's resources, from there.
# The desktop's window menu needs Wayland and Qt 6.5 with its private headers;
# without them the bar is the same and its icon opens nothing.
set(GOODINPUT_TOPBAR_DIR ${CMAKE_CURRENT_LIST_DIR})

# Every app carries this folder whole. A copy changed by itself stops here:
# change pdf/topbar in good-input-boring-apps, run its seal.sh, copy it again.
file(STRINGS ${GOODINPUT_TOPBAR_DIR}/topbar.sha256 sealed)
foreach(line IN LISTS sealed)
    string(REGEX MATCH "^([0-9a-f]+)  (.+)$" line "${line}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${GOODINPUT_TOPBAR_DIR}/${CMAKE_MATCH_2})
    file(SHA256 ${GOODINPUT_TOPBAR_DIR}/${CMAKE_MATCH_2} found)
    if(NOT found STREQUAL CMAKE_MATCH_1)
        message(SEND_ERROR "${GOODINPUT_TOPBAR_DIR}/${CMAKE_MATCH_2} is not as it was sealed: see README.md there")
    endif()
endforeach()
find_package(Qt6 REQUIRED COMPONENTS DBus Gui Quick)
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6GuiPrivate QUIET)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(GOODINPUT_WAYLAND QUIET IMPORTED_TARGET wayland-client>=1.20)
endif()

function(goodinput_topbar target)
    set(where /goodinput/topbar)
    if(ARGC GREATER 1)
        set(where ${ARGV1})
    endif()
    target_sources(${target} PRIVATE ${GOODINPUT_TOPBAR_DIR}/WindowMenu.cpp ${GOODINPUT_TOPBAR_DIR}/WindowMenu.h)
    set_target_properties(${target} PROPERTIES AUTOMOC ON)
    target_link_libraries(${target} PRIVATE Qt6::DBus Qt6::Quick)
    if(GOODINPUT_WAYLAND_FOUND AND TARGET Qt6::GuiPrivate AND Qt6_VERSION VERSION_GREATER_EQUAL 6.5)
        target_link_libraries(${target} PRIVATE Qt6::GuiPrivate PkgConfig::GOODINPUT_WAYLAND)
        target_compile_definitions(${target} PRIVATE GOODINPUT_WAYLAND_MENU)
    else()
        message(STATUS "Top bar: ${target} is built without the desktop's window menu")
    endif()
    qt_add_resources(${target} topbar PREFIX ${where} BASE ${GOODINPUT_TOPBAR_DIR}
        FILES ${GOODINPUT_TOPBAR_DIR}/TopBar.qml ${GOODINPUT_TOPBAR_DIR}/TopBarFade.qml
              ${GOODINPUT_TOPBAR_DIR}/fade-end.png ${GOODINPUT_TOPBAR_DIR}/fade-middle.png)
endfunction()
