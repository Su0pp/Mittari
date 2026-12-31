cmake_minimum_required(VERSION 3.21)
project(mittari VERSION 0.15.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Without this a plain `cmake -B build` makes a program that isn't optimised at all
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Type of build" FORCE)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Gui Qml Quick Network DBus)
qt_standard_project_setup()

qt_add_executable(mittari
    src/main.cpp
    src/series.h src/series.cpp
    src/history.h src/history.cpp
    src/graph.h src/graph.cpp
    src/nvml.h src/nvml.cpp
    src/systemmonitor.h src/systemmonitor.cpp
    src/appindex.h src/appindex.cpp
    src/iconprovider.h
    src/autostart.h src/autostart.cpp
    src/startup.h src/startup.cpp
    src/nix.h src/nix.cpp
    src/alerts.h src/alerts.cpp
    src/appusage.h src/appusage.cpp
    src/processtable.h src/processtable.cpp
    src/processmodel.h src/processmodel.cpp
    src/sysfs.h
    src/gpus.h src/gpus.cpp
    src/sensors.h src/sensors.cpp
    src/power.h src/power.cpp
    src/smart.h src/smart.cpp
    src/netapps.h src/netapps.cpp
    src/throttle.h src/throttle.cpp
    src/windows.h src/windows.cpp
    src/systemd.h src/systemd.cpp
    src/journal.h src/journal.cpp
    src/services.h src/services.cpp
    src/colorscheme.h src/colorscheme.cpp
    src/settings.h src/settings.cpp
)
target_include_directories(mittari PRIVATE src)

set_source_files_properties(qml/Theme.qml qml/Icons.qml qml/GraphTip.qml qml/GraphUsage.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(mittari
    URI Mittari
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/Icons.qml
        qml/Icon.qml
        qml/IconButton.qml
        qml/Tooltip.qml
        qml/ExpressiveShape.qml
        qml/Card.qml
        qml/StatChip.qml
        qml/UsageBar.qml
        qml/CoreBars.qml
        qml/GraphFrame.qml
        qml/GraphHover.qml
        qml/AlertsPopup.qml
        qml/GraphTip.qml
        qml/GraphUsage.qml
        qml/UsagePopup.qml
        qml/GraphBubble.qml
        qml/Segmented.qml
        qml/Legend.qml
        qml/NavRail.qml
        qml/OverviewPage.qml
        qml/ProcessesPage.qml
        qml/ProcessRow.qml
        qml/ProcessDetails.qml
        qml/SearchField.qml
        qml/SearchPalette.qml
        qml/AppIcon.qml
        qml/Button.qml
        qml/FilterChip.qml
        qml/ConfirmDialog.qml
        qml/ContextMenu.qml
        qml/Snackbar.qml
        qml/Fact.qml
        qml/SectionTitle.qml
        qml/CpuPage.qml
        qml/MemoryPage.qml
        qml/DisksPage.qml
        qml/NetworkPage.qml
        qml/GpuPage.qml
        qml/SensorsPage.qml
        qml/SettingsPage.qml
        qml/Switch.qml
        qml/Slider.qml
        qml/SettingRow.qml
        qml/PowerPage.qml
        qml/PageLoader.qml
        qml/StartupPage.qml
        qml/ServicesPage.qml
        qml/ServiceDetails.qml
        qml/WheelScroll.qml
)

# The app icon, built in for the window icon (installed to the icon theme below)
qt_add_resources(mittari "mittari_icon" PREFIX "/" FILES data/mittari.svg)

# Distributions that keep hwdata somewhere other than /usr/share can say where
set(MITTARI_PCI_IDS "" CACHE FILEPATH "The PCI ID database, for the names of graphics cards")
target_compile_definitions(mittari PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}" PCI_IDS="${MITTARI_PCI_IDS}")
# NVML is loaded at run time, so the app also runs without the NVIDIA driver.
target_link_libraries(mittari PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::DBus ${CMAKE_DL_LIBS})

include(GNUInstallDirs)
install(TARGETS mittari RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES mittari.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/mittari.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
