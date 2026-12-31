# Sources.cmake lists its paths relative to the repository root, while a
# subdirectory resolves relative source paths against its own directory.
set(MANO_DESKTOP_ABSOLUTE_SOURCES ${MANO_DESKTOP_SOURCES})
list(TRANSFORM MANO_DESKTOP_ABSOLUTE_SOURCES PREPEND "${PROJECT_SOURCE_DIR}/")

if(ANDROID)
    # SDLActivity loads the native entry point as libmain.so, and
    # scripts/build/Android.cmake stages it from obj/.
    add_library(main SHARED ${MANO_DESKTOP_ABSOLUTE_SOURCES})

    target_include_directories(
        main PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)

    target_link_libraries(main PRIVATE mano_game)

    set_target_properties(main PROPERTIES LIBRARY_OUTPUT_DIRECTORY
                                          "${CMAKE_BINARY_DIR}/obj")

    mano_configure_target(main)
else()
    if(WIN32)
        enable_language(RC)

        set(MANO_RC_ICON "${PROJECT_SOURCE_DIR}/assets/icons/manotete.ico")

        set(MANO_VERSION_TUPLE
            "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0"
        )

        # VERSIONINFO stays in sync with the single project() version; the icon
        # path is absolute because the rendered .rc lives in the build tree.
        configure_file("${PROJECT_SOURCE_DIR}/apps/desktop/manotete.rc.in"
                       "${CMAKE_BINARY_DIR}/generated/manotete.rc" @ONLY)

        set(MANO_RESOURCES "${CMAKE_BINARY_DIR}/generated/manotete.rc")
    endif()
    add_executable(manotete ${MANO_DESKTOP_ABSOLUTE_SOURCES} ${MANO_RESOURCES})

    target_include_directories(
        manotete PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)

    target_link_libraries(manotete PRIVATE mano_game)

    if(WIN32)
        set_target_properties(manotete PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
    mano_configure_target(manotete)
    mano_dist_configure_target(manotete)

    # The POST_BUILD command must live in the directory that owns the target;
    # the root build wires the dependency on mano_inference.
    if(MANO_BUILD_INFERENCE)
        add_custom_command(
            TARGET manotete
            POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${MANO_DIST_DIR}/models"
            COMMAND
                ${CMAKE_COMMAND} -E copy_directory
                "${PROJECT_SOURCE_DIR}/assets/models" "${MANO_DIST_DIR}/models"
            VERBATIM)
    endif()
endif()
