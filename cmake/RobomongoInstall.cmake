# Note for maintainers
# --------------------
#
# Do not use absolute paths in DESTINATION arguments for install() command.
# Because the same install code will be executed again by CPack. And CPack will
# change internally CMAKE_INSTALL_PREFIX to point to some temporary folder
# for package content.
#
#


# Temporary change
set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/install"
    CACHE STRING "Install path prefix, prepended onto install directories"
    FORCE)

if(SYSTEM_LINUX)
    set(bin_dir             bin)
    set(lib_dir             lib)
    set(resources_dir       share)
    set(license_dir         .)

    set(qt_plugins_dir      ${lib_dir})
    set(qt_conf_dir         ${bin_dir})
    set(qt_conf_plugins     "../lib")
elseif(SYSTEM_MACOSX)
    set(bundle_name         "robomongo.app")
    set(contents_path       ${bundle_name}/Contents)

    set(bin_dir             ${contents_path}/MacOS)
    set(styles_dir          ${contents_path}/MacOS/styles)
    set(lib_dir             ${contents_path}/Frameworks)
    set(resources_dir       ${contents_path}/Resources)
    set(license_dir         ${resources_dir})

    set(qt_plugins_dir      ${contents_path}/PlugIns/Qt)
    set(qt_conf_dir         ${resources_dir})
    set(qt_conf_plugins     "PlugIns/Qt")
elseif(SYSTEM_WINDOWS)
    set(bin_dir             .)
    set(styles_dir          ${bin_dir}/styles)
    set(lib_dir             .)
    set(resources_dir       ./resources)
    set(license_dir         .)

    set(qt_plugins_dir      ${lib_dir})
    set(qt_conf_dir         ${bin_dir})
    set(qt_conf_plugins     .)
endif()

# Generate qt.conf file
configure_file(
    "${CMAKE_SOURCE_DIR}/install/qt.conf.in"
    "${CMAKE_BINARY_DIR}/qt.conf")

# Install qt.conf file
install(
    FILES       "${CMAKE_BINARY_DIR}/qt.conf"
    DESTINATION "${qt_conf_dir}")

# Install OpenSSL dynamic lib files
if(NOT SYSTEM_WINDOWS)
    get_target_property(OPENSSL_SSL_LIBRARY ssl IMPORTED_LOCATION)
    get_target_property(OPENSSL_CRYPTO_LIBRARY crypto IMPORTED_LOCATION)
    get_filename_component(OPENSSL_SSL_LIBRARY_REAL "${OPENSSL_SSL_LIBRARY}" REALPATH)
    get_filename_component(OPENSSL_CRYPTO_LIBRARY_REAL "${OPENSSL_CRYPTO_LIBRARY}" REALPATH)
endif()

if(SYSTEM_WINDOWS)
    file(GLOB OPENSSL_RUNTIME_FILES
        "${OpenSSL_DIR}/libssl*.dll"
        "${OpenSSL_DIR}/libcrypto*.dll"
        "${OpenSSL_DIR}/bin/libssl*.dll"
        "${OpenSSL_DIR}/bin/libcrypto*.dll")
    install(
        FILES ${OPENSSL_RUNTIME_FILES}
        DESTINATION ${bin_dir})

    set(MONGO_DRIVER_RUNTIME_DIRS)
    foreach(mongo_driver_prefix ${MONGOCXX_PREFIX} ${BSONCXX_PREFIX})
        if(mongo_driver_prefix)
            list(APPEND MONGO_DRIVER_RUNTIME_DIRS "${mongo_driver_prefix}/bin")
        endif()
    endforeach()
    foreach(mongo_driver_lib_dir ${MONGOCXX_LIBRARY_DIRS} ${BSONCXX_LIBRARY_DIRS})
        if(mongo_driver_lib_dir)
            get_filename_component(mongo_driver_bin_dir "${mongo_driver_lib_dir}/../bin" ABSOLUTE)
            list(APPEND MONGO_DRIVER_RUNTIME_DIRS "${mongo_driver_bin_dir}")
        endif()
    endforeach()
    list(REMOVE_DUPLICATES MONGO_DRIVER_RUNTIME_DIRS)

    set(MONGO_DRIVER_RUNTIME_FILES)
    foreach(mongo_driver_runtime_dir ${MONGO_DRIVER_RUNTIME_DIRS})
        file(GLOB mongo_driver_runtime_files
            "${mongo_driver_runtime_dir}/mongoc*.dll"
            "${mongo_driver_runtime_dir}/bson*.dll"
            "${mongo_driver_runtime_dir}/z*.dll"
            "${mongo_driver_runtime_dir}/utf8proc*.dll")
        list(APPEND MONGO_DRIVER_RUNTIME_FILES ${mongo_driver_runtime_files})
    endforeach()
    if(MONGO_DRIVER_RUNTIME_FILES)
        list(REMOVE_DUPLICATES MONGO_DRIVER_RUNTIME_FILES)
        install(
            FILES ${MONGO_DRIVER_RUNTIME_FILES}
            DESTINATION ${bin_dir})
    endif()
elseif(SYSTEM_MACOSX)
    install(
        FILES 
        "${OPENSSL_SSL_LIBRARY_REAL}"
        "${OPENSSL_CRYPTO_LIBRARY_REAL}"
        DESTINATION ${lib_dir})
elseif(SYSTEM_LINUX)
    install(
        FILES 
        "${OPENSSL_SSL_LIBRARY_REAL}"
        "${OPENSSL_CRYPTO_LIBRARY_REAL}"
        DESTINATION ${lib_dir})         
endif()

# Install binary
install(
    TARGETS robomongo
    RUNTIME DESTINATION ${bin_dir}
    BUNDLE DESTINATION .)

# Install license, copyright and changelogs files
install(
    FILES
        ${CMAKE_SOURCE_DIR}/LICENSE
        ${CMAKE_SOURCE_DIR}/COPYRIGHT
        ${CMAKE_SOURCE_DIR}/CHANGELOG.md
        ${CMAKE_SOURCE_DIR}/DESCRIPTION
    DESTINATION ${license_dir})

# Install common dependencies
SET(QT_LIBS Core Gui Widgets PrintSupport Network Xml)
set(QT_STYLES_DIR ${Qt5Core_DIR}/../../../plugins/styles/)
set(QT_BIN_DIR ${Qt5Core_DIR}/../../../bin/)
set(QT_RESOURCES_DIR ${Qt5Core_DIR}/../../../resources/)

if(NOT SYSTEM_MACOSX)
    install_qt_lib(${QT_LIBS})
    install_qt_plugins(QGifPlugin QICOPlugin)
    install_icu_libs()
endif()

if(SYSTEM_LINUX)
    install_qt_lib(XcbQpa DBus)
    install_qt_plugins(
        QXcbIntegrationPlugin)

    # Input methods. Qt looks for these plugins inside the bundle, so without
    # them composition does not work at all: with a layout such as "English
    # (United States, International)" the apostrophe is a dead key and typing it
    # does nothing unless the user reaches for Ctrl+' to bypass composition.
    foreach(_input_context
            QComposePlatformInputContextPlugin
            QIbusPlatformInputContextPlugin)
        if(TARGET Qt5::${_input_context})
            install_qt_plugins(${_input_context})
        endif()
    endforeach()
        
    # robomongo Linux fix: do not hardcode the libstdc++ minor version
    # (e.g. 6.0.28); resolve the real file behind libstdc++.so.6 instead.
    get_filename_component(LIBSTDCXX_REALPATH
        "/usr/lib/x86_64-linux-gnu/libstdc++.so.6" REALPATH)
    install(
        FILES
            "/usr/lib/x86_64-linux-gnu/libstdc++.so.6"
            "${LIBSTDCXX_REALPATH}"
        DESTINATION ${lib_dir})

    # robomongo: bundle the modern MongoDB C++ driver (mongocxx/bsoncxx)
    # and the C driver libraries it depends on next to the application.
    # Each library is installed under its SONAME, which is what the binary
    # records as NEEDED entry (e.g. libmongocxx.so._noabi, libmongoc-1.0.so.0).
    find_program(OBJDUMP_EXECUTABLE NAMES objdump)
    foreach(_driver_lib mongocxx bsoncxx mongoc-1.0 bson-1.0 mongocrypt)
        find_library(_driver_lib_path NAMES ${_driver_lib}
            HINTS ${MONGOCXX_LIBRARY_DIRS} ${MONGOC_LEGACY_LIBRARY_DIRS})
        if(NOT _driver_lib_path)
            message(WARNING "Could not bundle MongoDB driver library: ${_driver_lib}")
            continue()
        endif()
        get_filename_component(_driver_lib_real "${_driver_lib_path}" REALPATH)
        set(_driver_lib_soname "")
        if(OBJDUMP_EXECUTABLE)
            execute_process(
                COMMAND ${OBJDUMP_EXECUTABLE} -p "${_driver_lib_real}"
                OUTPUT_VARIABLE _driver_lib_objdump
                ERROR_QUIET)
            string(REGEX MATCH "SONAME +([^ \n\r]+)" _ "${_driver_lib_objdump}")
            set(_driver_lib_soname "${CMAKE_MATCH_1}")
        endif()
        if(NOT _driver_lib_soname)
            get_filename_component(_driver_lib_soname "${_driver_lib_real}" NAME)
        endif()
        install(FILES "${_driver_lib_real}" DESTINATION ${lib_dir}
            RENAME "${_driver_lib_soname}")
        unset(_driver_lib_path CACHE)
    endforeach()
elseif(SYSTEM_MACOSX)
    # Install icon
    install(
        FILES       "${CMAKE_SOURCE_DIR}/install/macosx/robomongo.icns"
        DESTINATION "${resources_dir}")

    find_program(MACDEPLOYQT_EXECUTABLE
        NAMES macdeployqt
        HINTS "${QT_BIN_DIR}" "/opt/homebrew/opt/qt@5/bin" "/usr/local/opt/qt@5/bin")

    set(MONGOCXX_RUNTIME_LIBRARY "${MONGOCXX_LIBDIR}/libmongocxx._noabi.dylib")
    set(BSONCXX_RUNTIME_LIBRARY "${BSONCXX_LIBDIR}/libbsoncxx._noabi.dylib")

    # The C++ driver is required; the legacy C driver, zstd and OpenSSL are not
    # listed here because RobomongoMacBundleRuntime.cmake copies whatever
    # otool -L reports, by real name. That covers the drivers built from source
    # in CI (libmongoc-1.0, static OpenSSL, no zstd) as well as the Homebrew
    # setup (libmongoc2.2, libzstd, shared OpenSSL).
    foreach(required_runtime
            MACDEPLOYQT_EXECUTABLE
            MONGOCXX_RUNTIME_LIBRARY
            BSONCXX_RUNTIME_LIBRARY)
        if(NOT EXISTS "${${required_runtime}}")
            message(FATAL_ERROR
                "Required macOS runtime file is missing: ${required_runtime}=${${required_runtime}}")
        endif()
    endforeach()

    set(MACOS_DEP_SEARCH_DIRS
        ${OPENSSL_LIBRARY_DIR}
        ${MONGOCXX_LIBDIR}
        ${BSONCXX_LIBDIR}
        ${MONGOC_LEGACY_LIBDIR}
        ${BSON_LEGACY_LIBDIR}
        "/opt/homebrew/opt/mongo-c-driver/lib"
        "/opt/homebrew/opt/mongo-cxx-driver/lib"
        "/opt/homebrew/opt/zstd/lib"
        "/opt/homebrew/lib"
        "/usr/local/opt/mongo-c-driver/lib"
        "/usr/local/opt/mongo-cxx-driver/lib"
        "/usr/local/opt/zstd/lib"
        "/usr/local/lib")
    list(REMOVE_DUPLICATES MACOS_DEP_SEARCH_DIRS)

    configure_file(
        "${CMAKE_SOURCE_DIR}/cmake/RobomongoMacBundleRuntime.cmake.in"
        "${CMAKE_BINARY_DIR}/RobomongoMacBundleRuntime.cmake"
        @ONLY)
    install(SCRIPT "${CMAKE_BINARY_DIR}/RobomongoMacBundleRuntime.cmake")
elseif(SYSTEM_WINDOWS)
    install_qt_plugins(
        QWindowsIntegrationPlugin
        QMinimalIntegrationPlugin
        QOffscreenIntegrationPlugin)

    # Install Styles
    install(FILES "${QT_STYLES_DIR}/qwindowsvistastyle.dll" DESTINATION ${styles_dir})

    # Install runtime libraries:
    # msvcp120.dll
    # msvcr120.dll
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
    include(InstallRequiredSystemLibraries)
endif()
