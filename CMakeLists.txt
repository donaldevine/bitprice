cmake_minimum_required(VERSION 3.21)
project(bitprice LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB bitprice_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM bitprice_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(bitprice_core STATIC ${bitprice_sources})
target_include_directories(bitprice_core PUBLIC src)
target_link_libraries(bitprice_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(bitprice_core PUBLIC -Wall -Wextra)

add_executable(bitprice src/main.cpp src/resources.qrc)
target_link_libraries(bitprice PRIVATE bitprice_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(bitprice_tests tests/bitprice_tests.cpp src/resources.qrc)
target_link_libraries(bitprice_tests PRIVATE bitprice_core Qt6::Test)
add_test(NAME bitprice_tests COMMAND bitprice_tests)
set_tests_properties(bitprice_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# The bar widget's parsing is plain JavaScript, tested wherever Node is present.
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
  add_test(NAME bar_widget_tests COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/plugin/tests/model.test.js)
endif()

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS bitprice RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/bitprice.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/bitprice.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/bitprice)
