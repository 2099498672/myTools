cmake_minimum_required(VERSION 3.21)

project(MyTool VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(WIN32)
    enable_language(RC)
    set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} -I${CMAKE_CURRENT_SOURCE_DIR}/resources")
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Svg SerialPort Core5Compat Multimedia MultimediaWidgets)

set(VTERM_LIBRARY "${CMAKE_PREFIX_PATH}/lib/libvterm.a")
if(NOT EXISTS "${VTERM_LIBRARY}")
    find_library(VTERM_LIBRARY NAMES vterm)
endif()

find_library(SSH2_LIBRARY NAMES ssh2)
if(NOT SSH2_LIBRARY)
    message(FATAL_ERROR "libssh2 not found")
endif()

qt_add_executable(MyTool WIN32
    src/main.cpp
    src/core/ToolRegistry.cpp
    src/core/ClipboardStore.cpp
    src/core/AnimProbe.cpp
    src/core/AutoStart.cpp
    src/ui/MainWindow.cpp
    src/ui/HomePage.cpp
    src/ui/ToolCard.cpp
    src/ui/LogoWidget.cpp
    src/ui/TabStrip.cpp
    src/ui/Pane.cpp
    src/ui/ToolPage.cpp
    src/ui/WorkspaceView.cpp
    src/ui/DetachedWindow.cpp
    src/ui/IconFactory.cpp
    src/ui/SvgButton.cpp
    src/ui/RoundedComboBox.cpp
    src/ui/SmoothScrollArea.cpp
    src/ui/TitleBar.cpp
    src/ui/ActivityBar.cpp
    src/ui/StatusBar.cpp
    src/ui/SettingsPage.cpp
    src/ui/ToolScaffold.cpp
    src/ui/DownloadsPanel.cpp
    src/ui/BookmarkBar.cpp
    src/ui/FilePickerDialog.cpp
    src/ui/UiKit.cpp
    src/tools/JsonTool.cpp
    src/tools/MarkdownTool.cpp
    src/tools/Base64Tool.cpp
    src/tools/TimestampTool.cpp
    src/tools/UuidTool.cpp
    src/tools/FileExplorerTool.cpp
    src/tools/PdfTool.cpp
    src/tools/CalculatorTool.cpp
    src/tools/ClipboardTool.cpp
    src/tools/SerialTool.cpp
    src/tools/TerminalTool.cpp
    src/tools/SshTool.cpp
    src/tools/BrowserTool.cpp
    src/core/ConPtySession.cpp
    src/core/SshSession.cpp
    src/core/SessionRecorder.cpp
    src/core/PdfHistory.cpp
    src/core/SerialPortWorker.cpp
    src/ui/TerminalWidget.cpp
    src/ui/WebView2Host.cpp
    resources/resources.qrc
)

target_include_directories(MyTool PRIVATE
    src
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2"
)

target_link_libraries(MyTool PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Svg
    Qt6::SerialPort
    Qt6::Core5Compat
    Qt6::Multimedia
    Qt6::MultimediaWidgets
    ${VTERM_LIBRARY}
    ${SSH2_LIBRARY}
    ws2_32
)

if(WIN32)
    target_sources(MyTool PRIVATE resources/app.rc)
    target_link_libraries(MyTool PRIVATE dwmapi crypt32)
endif()

if(MSVC)
    target_compile_options(MyTool PRIVATE /utf-8 /W3)
else()
    target_compile_options(MyTool PRIVATE -Wall -Wextra -finput-charset=UTF-8)
endif()

set_target_properties(MyTool PROPERTIES
    WIN32_EXECUTABLE TRUE
    OUTPUT_NAME "mTools"
)

add_custom_command(TARGET MyTool POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:MyTool>/tools"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/tools/7zr.exe"
            "$<TARGET_FILE_DIR:MyTool>/tools/7zr.exe"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2/WebView2Loader.dll"
            "$<TARGET_FILE_DIR:MyTool>/WebView2Loader.dll"
)
