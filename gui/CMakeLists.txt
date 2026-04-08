cmake_minimum_required(VERSION 3.16)
project(cachyos-installer-gui
        VERSION 0.0.1
        LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 Concurrent)
qt_standard_project_setup()

# Suppress QML policy warnings
if(COMMAND qt_policy)
    qt_policy(SET QTP0001 NEW)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_executable(cachyos-installer-gui
    main.cpp
    backend/InstallerBackend.cpp
    backend/InstallWorker.cpp
    backend/KeyedListModel.cpp
    backend/LogModel.cpp
    backend/PackageModel.cpp
    backend/PartitionEditor.cpp
)
# dev builds show the in-tree net profiles; the installed fallback is whatever the host shipped
if(ENABLE_DEVENV)
    target_compile_definitions(cachyos-installer-gui PRIVATE COS_DEV_NET_PROFILES="file://${CMAKE_CURRENT_SOURCE_DIR}/../net-profiles.toml")
endif()

set_source_files_properties(qml/WizardState.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

file(GLOB GUI_ASSETS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS
    assets/branding/*.png
    assets/bootloaders/*.webp
    assets/desktops/*.webp
    assets/desktops/*.png
)

qt_add_qml_module(cachyos-installer-gui
    URI CachyInstaller
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/CachyInstaller
    QML_FILES
        qml/main.qml
        qml/WizardState.qml
        qml/pages/WelcomePage.qml
        qml/pages/partition/ModeSelector.qml
        qml/pages/partition/ReplacePicker.qml
        qml/pages/partition/ManualEditor.qml
        qml/pages/partition/AlongsideEditor.qml
        qml/pages/partition/PartitionBar.qml
        qml/pages/DesktopPage.qml
        qml/pages/InstallPage.qml
        qml/pages/FinishedPage.qml
        qml/pages/RegionPage.qml
        qml/pages/DiskPage.qml
        qml/pages/SoftwarePage.qml
        qml/pages/AccountPage.qml
        qml/pages/ReviewPage.qml
        qml/components/WizardPage.qml
        qml/components/WizardFooter.qml
        qml/components/Notice.qml
        qml/components/EmptyState.qml
        qml/components/Card.qml
        qml/components/PasswordStrengthMeter.qml
        qml/components/PageTitle.qml
        qml/components/PasswordField.qml
        qml/components/InlineError.qml
        qml/components/PartitionDialog.qml
        qml/components/InstallLog.qml
        qml/components/Format.js
        qml/components/Partitions.js
    RESOURCES
        ${GUI_ASSETS}
)

# Noctalia Commons module

# Mark all Commons files as singletons and fix resource aliases
set_source_files_properties(noctalia/Commons/Style.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE QT_RESOURCE_ALIAS Style.qml)
set_source_files_properties(noctalia/Commons/Colors.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE QT_RESOURCE_ALIAS Colors.qml)
set_source_files_properties(noctalia/Commons/Icons.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE QT_RESOURCE_ALIAS Icons.qml)
set_source_files_properties(noctalia/Commons/IconsTabler.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE QT_RESOURCE_ALIAS IconsTabler.qml)

# Fix font resource alias to avoid path doubling
set_source_files_properties(noctalia/Assets/Fonts/tabler/noctalia-tabler-icons.ttf PROPERTIES
    QT_RESOURCE_ALIAS Assets/Fonts/tabler/noctalia-tabler-icons.ttf)

qt_add_qml_module(noctalia-commons
    URI noctalia.Commons
    VERSION 1.0
    STATIC
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/noctalia/Commons
    QML_FILES
        noctalia/Commons/Style.qml
        noctalia/Commons/Colors.qml
        noctalia/Commons/Icons.qml
        noctalia/Commons/IconsTabler.qml
    RESOURCES
        noctalia/Assets/Fonts/tabler/noctalia-tabler-icons.ttf
)

# Noctalia Widgets module

# Fix resource aliases for all widget files to avoid path doubling
set(NOCTALIA_WIDGETS
    NButton NText NIcon NLabel NHeader NTextInput NComboBox NCheckbox
    NRadioButton NToggle NBox NScrollView NListView
    NLinearGauge NBusyIndicator NCollapsible NDivider NIconButton
    NSearchableComboBox NComboRoles
)
foreach(widget ${NOCTALIA_WIDGETS})
    set_source_files_properties(noctalia/Widgets/${widget}.qml PROPERTIES
        QT_RESOURCE_ALIAS ${widget}.qml)
endforeach()

qt_add_qml_module(noctalia-widgets
    URI noctalia.Widgets
    VERSION 1.0
    STATIC
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/noctalia/Widgets
    QML_FILES
        noctalia/Widgets/NButton.qml
        noctalia/Widgets/NText.qml
        noctalia/Widgets/NIcon.qml
        noctalia/Widgets/NLabel.qml
        noctalia/Widgets/NHeader.qml
        noctalia/Widgets/NTextInput.qml
        noctalia/Widgets/NComboBox.qml
        noctalia/Widgets/NCheckbox.qml
        noctalia/Widgets/NRadioButton.qml
        noctalia/Widgets/NToggle.qml
        noctalia/Widgets/NBox.qml
        noctalia/Widgets/NScrollView.qml
        noctalia/Widgets/NListView.qml
        noctalia/Widgets/NLinearGauge.qml
        noctalia/Widgets/NBusyIndicator.qml
        noctalia/Widgets/NCollapsible.qml
        noctalia/Widgets/NDivider.qml
        noctalia/Widgets/NIconButton.qml
        noctalia/Widgets/NSearchableComboBox.qml
        noctalia/Widgets/NComboRoles.qml
    DEPENDENCIES noctalia.Commons
)

target_include_directories(cachyos-installer-gui PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/backend
)

target_link_libraries(cachyos-installer-gui PRIVATE
    cachyos::installer-lib
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Concurrent
    spdlog::spdlog
    fmt::fmt
    noctalia-commonsplugin
    noctalia-widgetsplugin
)

target_compile_features(cachyos-installer-gui PRIVATE cxx_std_23)

if(COS_INSTALLER_BUILD_TESTS)
    qt_add_executable(test-gui_models
        tests/unit-gui_models.cpp
        backend/KeyedListModel.cpp
        backend/LogModel.cpp
        backend/PackageModel.cpp
    )
    target_include_directories(test-gui_models PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/backend)
    target_link_libraries(test-gui_models PRIVATE Qt6::Qml cachyos::installer-lib gucc::gucc doctest::doctest)
    add_test(NAME test-gui_models COMMAND test-gui_models WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

install(
    TARGETS cachyos-installer-gui
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
