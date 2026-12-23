# Keep the core export independent of the renderer and its toolkit dependency.
set(sb_package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/SrvrBrowser")
set(sb_header_dir "${CMAKE_INSTALL_INCLUDEDIR}/srvr_browser")
set_target_properties(srvr_browser_core PROPERTIES EXPORT_NAME core)
set_target_properties(srvr_browser_srvrui PROPERTIES EXPORT_NAME srvrui)
install(TARGETS srvr_browser_core EXPORT SrvrBrowserCore
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development)
install(TARGETS srvr_browser_srvrui EXPORT SrvrBrowserRender
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development)
install(FILES include/srvr_browser/view.h include/srvr_browser/site.h
    include/srvr_browser/accessibility.h include/srvr_browser/srvrui.h
    "${CMAKE_CURRENT_BINARY_DIR}/generated/srvr_browser/version.h"
    DESTINATION "${sb_header_dir}" COMPONENT Development)

set(sb_has_coretext OFF)
if(TARGET srvr_browser_coretext)
    set(sb_has_coretext ON)
    set_target_properties(srvr_browser_coretext PROPERTIES EXPORT_NAME coretext)
    install(TARGETS srvr_browser_coretext EXPORT SrvrBrowserRender
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development)
    install(FILES include/srvr_browser/coretext.h
        DESTINATION "${sb_header_dir}" COMPONENT Development)
endif()
foreach(export IN ITEMS SrvrBrowserCore SrvrBrowserRender)
    install(EXPORT ${export} NAMESPACE SrvrBrowser::
        DESTINATION "${sb_package_dir}" COMPONENT Development)
endforeach()

configure_package_config_file(cmake/SrvrBrowserConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/SrvrBrowserConfig.cmake"
    INSTALL_DESTINATION "${sb_package_dir}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/SrvrBrowserConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/SrvrBrowserConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/SrvrBrowserConfigVersion.cmake"
    DESTINATION "${sb_package_dir}" COMPONENT Development)
install(FILES examples/embed/CMakeLists.txt examples/embed/main.c
    DESTINATION "${CMAKE_INSTALL_DATADIR}/srvrBrowser/examples/embed" COMPONENT Development)
install(FILES docs/embedding.md
    DESTINATION "${CMAKE_INSTALL_DATADIR}/srvrBrowser" COMPONENT Development)
if(SB_BUILD_VIEWER)
    # Reuse the local viewer as a source example. Its portable rendering path
    # depends only on the installed public headers and the SDL3 toolkit host.
    set(sb_viewer_dir "${CMAKE_INSTALL_DATADIR}/srvrBrowser/examples/viewer")
    install(FILES cmake/ViewerExample.cmake.in
        DESTINATION "${sb_viewer_dir}" RENAME CMakeLists.txt COMPONENT Development)
    install(FILES apps/viewer/main.c apps/viewer/viewer.c apps/viewer/viewer.h
        apps/viewer/field.c apps/viewer/picker.c apps/viewer/local.c apps/viewer/local.h
        tests/test_links.c examples/harbour.html examples/report.html
        DESTINATION "${sb_viewer_dir}" COMPONENT Development)
endif()
install(FILES third_party/whatwg/LICENSE
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/srvrBrowser" RENAME WHATWG-LICENSE.txt COMPONENT Development)
install(FILES third_party/UNICODE-LICENSE.txt
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/srvrBrowser" COMPONENT Development)

if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME installed_consumer COMMAND "${CMAKE_COMMAND}"
        "-Dbuild_dir=${CMAKE_CURRENT_BINARY_DIR}" "-Dsource_dir=${CMAKE_CURRENT_SOURCE_DIR}"
        "-Dsrvrui_dir=${SrvrUI_DIR}" "-Dcoretext=${sb_has_coretext}"
        "-Dviewer=${SB_BUILD_VIEWER}"
        "-Dconfig=$<CONFIG>" "-Dgenerator=${CMAKE_GENERATOR}"
        "-Dplatform=${CMAKE_GENERATOR_PLATFORM}" "-Dtoolset=${CMAKE_GENERATOR_TOOLSET}"
        "-Dcompiler=${CMAKE_C_COMPILER}" "-Darchitecture=${CMAKE_OSX_ARCHITECTURES}"
        "-Ddatadir=${CMAKE_INSTALL_DATADIR}" "-Dincludedir=${CMAKE_INSTALL_INCLUDEDIR}"
        "-Dlibdir=${CMAKE_INSTALL_LIBDIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_install.cmake")
    set_tests_properties(installed_consumer PROPERTIES RUN_SERIAL TRUE TIMEOUT 90)
endif()
