# Private build-tree bundles. Sign generated copies ad hoc without a developer identity.
set(xpc_src "${CMAKE_CURRENT_SOURCE_DIR}/apps/renderer/xpc")
set(xpc_dir "${CMAKE_CURRENT_BINARY_DIR}/xpc")
set(xpc_out "${xpc_dir}/$<CONFIG>")
file(WRITE "${xpc_dir}/marker.txt" "SrvrBrowser test fixture outside all bundles\n")

function(renderer_bundle host client service)
    set(app "${xpc_out}/${host}.app")
    set(nested "${app}/Contents/XPCServices/Renderer.xpc")
    set(exe "${app}/Contents/MacOS/${host}")
    set(helper "${nested}/Contents/MacOS/Renderer")
    if("${ARGV3}" STREQUAL "WINDOW")
        set(host_flags "<key>NSHighResolutionCapable</key><true/>")
    else()
        set(host_flags "<key>LSBackgroundOnly</key><true/>")
    endif()
    set(plists "${xpc_dir}/metadata/${host}")
    foreach(name IN ITEMS Host Renderer)
        configure_file("${xpc_src}/${name}.plist.in" "${plists}/${name}.plist" @ONLY)
    endforeach()
    target_sources(${client} PRIVATE "${xpc_src}/client.c")
    target_include_directories(${client} PRIVATE "${xpc_src}")
    target_compile_options(${client} PRIVATE -fblocks)
    target_compile_definitions(${client} PRIVATE RENDER_SERVICE="org.srvros.SrvrBrowser.${host}.Renderer")
    add_executable(${service} "${xpc_src}/service.c")
    target_link_libraries(${service} PRIVATE render_paint)
    target_compile_options(${service} PRIVATE -fblocks)
    add_custom_command(OUTPUT "${exe}" "${helper}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${app}/Contents/MacOS" "${nested}/Contents/MacOS"
        COMMAND "${CMAKE_COMMAND}" -E copy "${plists}/Host.plist" "${app}/Contents/Info.plist"
        COMMAND "${CMAKE_COMMAND}" -E copy "${plists}/Renderer.plist" "${nested}/Contents/Info.plist"
        COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:${service}>" "${helper}"
        COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:${client}>" "${exe}"
        COMMAND /usr/bin/codesign --force --sign - --timestamp=none
            --entitlements "${xpc_src}/Renderer.entitlements" "${nested}"
        COMMAND /usr/bin/codesign --force --sign - --timestamp=none "${app}"
        COMMAND /usr/bin/codesign --verify --strict "${nested}"
        COMMAND /usr/bin/codesign --verify --strict "${app}"
        DEPENDS ${service} ${client} "${plists}/Host.plist" "${plists}/Renderer.plist"
            "${xpc_src}/Renderer.entitlements" "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
        VERBATIM)
    add_custom_target(${host}_bundle DEPENDS "${exe}" "${helper}")
endfunction()

add_library(render_xpc_decode STATIC "${xpc_src}/decode.c")
target_compile_options(render_xpc_decode PUBLIC -fblocks)
target_include_directories(render_xpc_decode PUBLIC "${xpc_src}")
target_link_libraries(render_xpc_decode PUBLIC render_frame)
browser_test(renderer_xpc_decode render_xpc_decode)

add_executable(test_renderer_xpc tests/test_renderer_xpc.c tests/test_renderer_xpc_admission.c
    "${xpc_src}/run.c")
target_link_libraries(test_renderer_xpc PRIVATE render_xpc_decode srvr_browser_srvrui Threads::Threads)
renderer_bundle(RendererTest test_renderer_xpc renderer_service)
foreach(target IN ITEMS test_renderer_xpc renderer_service)
    target_compile_definitions(${target} PRIVATE RENDER_TEST_MARKER="${xpc_dir}/marker.txt")
endforeach()

add_executable(render_xpc_cli apps/renderer/render.c "${xpc_src}/run.c")
target_compile_definitions(render_xpc_cli PRIVATE SB_RENDER_XPC=1)
target_link_libraries(render_xpc_cli PRIVATE render_input render_xpc_decode)
renderer_bundle(SrvrRender render_xpc_cli renderer_cli_service)
add_custom_target(renderer_xpc_bundle ALL)
add_dependencies(renderer_xpc_bundle SrvrRender_bundle RendererTest_bundle test_renderer_xpc_decode)

set(xpc_bundle_checks "${xpc_out}/RendererTest.app" "${xpc_out}/SrvrRender.app")
if(SB_BUILD_VIEWER)
    # The transport is selected at link time. Neither window program links
    # the subprocess launcher. Only the oracle in the test host links the engine.
    add_library(render_xpc_window STATIC apps/renderer/queue.c apps/renderer/window.c
        "${xpc_src}/run.c")
    target_compile_definitions(render_xpc_window PUBLIC SB_RENDER_XPC=1)
    target_link_libraries(render_xpc_window PUBLIC render_input render_xpc_decode
        SrvrUI::srvrui_sdl3 PRIVATE Threads::Threads)
    add_executable(render_xpc_window_host apps/renderer/window_main.c)
    target_link_libraries(render_xpc_window_host PRIVATE render_xpc_window)
    renderer_bundle(SrvrRenderWindow render_xpc_window_host renderer_window_service WINDOW)

    add_executable(test_renderer_xpc_window tests/test_renderer_xpc_window.c
        tests/test_renderer_window.c tests/test_renderer_window_reload.c tests/test_renderer_xpc_admission.c)
    target_link_libraries(test_renderer_xpc_window PRIVATE render_xpc_window
        srvr_browser_srvrui Threads::Threads)
    renderer_bundle(RendererWindowTest test_renderer_xpc_window renderer_window_test_service WINDOW)
    target_compile_definitions(renderer_window_test_service PRIVATE
        RENDER_TEST_MARKER="${xpc_dir}/marker.txt")
    add_dependencies(renderer_xpc_bundle SrvrRenderWindow_bundle RendererWindowTest_bundle)
    set(xpc_window_test "${xpc_out}/RendererWindowTest.app/Contents/MacOS/RendererWindowTest")
    set(xpc_window_host "${xpc_out}/SrvrRenderWindow.app/Contents/MacOS/SrvrRenderWindow")
    list(APPEND xpc_bundle_checks "${xpc_out}/SrvrRenderWindow.app" "${xpc_out}/RendererWindowTest.app")

    add_test(NAME renderer_xpc_window COMMAND "${xpc_window_test}" present "${fixture}")
    add_test(NAME renderer_xpc_window_reload COMMAND "${xpc_window_test}" reload "${fixture}")
    add_test(NAME renderer_xpc_window_recovery COMMAND "${xpc_window_test}" recovery)
    set_tests_properties(renderer_xpc_window renderer_xpc_window_reload renderer_xpc_window_recovery
        PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_VIDEO_DRIVER=dummy" TIMEOUT 45)
    if(Python3_Interpreter_FOUND)
        add_test(NAME renderer_xpc_window_cli COMMAND Python3::Interpreter
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_renderer_window.py" "${xpc_window_host}" "${fixture}")
        set_tests_properties(renderer_xpc_window_cli PROPERTIES TIMEOUT 30)
    endif()
endif()

add_test(NAME renderer_xpc COMMAND "${xpc_out}/RendererTest.app/Contents/MacOS/RendererTest" "${fixture}")
set_tests_properties(renderer_xpc PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
if(Python3_Interpreter_FOUND)
    add_test(NAME renderer_xpc_bundle COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_xpc_bundle.py"
        ${xpc_bundle_checks})
    add_test(NAME renderer_xpc_cli COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_render_cli.py"
        "${xpc_out}/SrvrRender.app/Contents/MacOS/SrvrRender" "${fixture}")
    add_test(NAME renderer_xpc_parity COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_renderer_parity.py"
        "$<TARGET_FILE:srvr-render>" "${xpc_out}/SrvrRender.app/Contents/MacOS/SrvrRender")
    add_dependencies(renderer_xpc_bundle srvr-render)
    set_tests_properties(renderer_xpc_bundle renderer_xpc_cli renderer_xpc_parity PROPERTIES TIMEOUT 45)
endif()
