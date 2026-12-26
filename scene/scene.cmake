# goodinput_scene(<program>): the lake shore, its day and its clock, for
#     import co.goodinput.scene
#     import "qrc:/goodinput/scene"
# Drawing it needs Qt's SVG pictures on the computer (qt6-svg).
set(GOODINPUT_SCENE_DIR ${CMAKE_CURRENT_LIST_DIR})

# Every program carries this folder whole. A copy changed by itself stops
# here: change split-rock's, run its seal.sh, copy it again.
file(STRINGS ${GOODINPUT_SCENE_DIR}/scene.sha256 sealed)
foreach(line IN LISTS sealed)
    string(REGEX MATCH "^([0-9a-f]+)  (.+)$" line "${line}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${GOODINPUT_SCENE_DIR}/${CMAKE_MATCH_2})
    file(SHA256 ${GOODINPUT_SCENE_DIR}/${CMAKE_MATCH_2} found)
    if(NOT found STREQUAL CMAKE_MATCH_1)
        message(SEND_ERROR "${GOODINPUT_SCENE_DIR}/${CMAKE_MATCH_2} is not as it was sealed: see README.md there")
    endif()
endforeach()
find_package(Qt6 REQUIRED COMPONENTS Quick)

function(goodinput_scene target)
    target_sources(${target} PRIVATE ${GOODINPUT_SCENE_DIR}/SceneHost.cpp ${GOODINPUT_SCENE_DIR}/SceneHost.h)
    set_target_properties(${target} PROPERTIES AUTOMOC ON)
    target_link_libraries(${target} PRIVATE Qt6::Quick)
    set(files Day.js Drawing.js Shore.js Drawn.qml Falling.qml Lake.qml SceneClock.qml Tree.qml)
    list(TRANSFORM files PREPEND ${GOODINPUT_SCENE_DIR}/)
    qt_add_resources(${target} scene PREFIX /goodinput/scene BASE ${GOODINPUT_SCENE_DIR} FILES ${files})
endfunction()
