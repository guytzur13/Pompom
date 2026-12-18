cmake_minimum_required(VERSION 3.16)
project(PompomPet CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# SFML 2.6 from Homebrew (brew install sfml@2) - Apple Silicon and Intel paths
if(APPLE)
    enable_language(OBJCXX)
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew/opt/sfml@2" "/usr/local/opt/sfml@2")
endif()

find_package(SFML 2.5 COMPONENTS graphics window system audio REQUIRED)

set(SOURCES
    src/main.cpp
    src/App.cpp
    src/Pet.cpp
    src/Robot.cpp
    src/Robot3D.cpp
    src/Sounds.cpp
    src/Particle.cpp
    src/FurTexture.cpp
    src/ImageLoader.cpp
)

if(APPLE)
    # A real macOS app (Pompom.app), with the desktop features written in Objective-C++
    add_executable(PompomPet MACOSX_BUNDLE ${SOURCES} src/Desktop_mac.mm src/Chat_mac.mm src/Moodle_mac.mm)
    set_target_properties(PompomPet PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "Pompom"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.pompom.desktoppet"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/Info.plist.in")   # includes the "may I use Mail?" text
    target_compile_definitions(PompomPet PRIVATE GL_SILENCE_DEPRECATION)
    target_link_libraries(PompomPet "-framework Cocoa" "-framework OpenGL" "-framework PDFKit" "-framework Security" "-framework WebKit")

    # After every build, install a copy to ~/Applications/Pompom.app.
    # That copy is the one that starts automatically when you log in.
    add_custom_command(TARGET PompomPet POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -rf "$ENV{HOME}/Applications/Pompom.app"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "$<TARGET_BUNDLE_DIR:PompomPet>" "$ENV{HOME}/Applications/Pompom.app"
        COMMENT "Installing Pompom.app to ~/Applications")
else()
    add_executable(PompomPet ${SOURCES} src/Desktop_other.cpp)
endif()

# Put your character pictures in the "assets" folder (see assets/HOW_TO_ADD_PICTURES.md)
target_compile_definitions(PompomPet PRIVATE ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")

target_link_libraries(PompomPet sfml-graphics sfml-window sfml-system sfml-audio)
