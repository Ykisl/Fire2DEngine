set(FIRE2D_ANDROID_SDK_ROOT "" CACHE PATH
    "Android SDK root (empty: ANDROID_HOME/ANDROID_SDK_ROOT or the default local SDK)")

if(NOT FIRE2D_ANDROID_SDK_ROOT)
    if(DEFINED ENV{ANDROID_HOME} AND NOT "$ENV{ANDROID_HOME}" STREQUAL "")
        set(FIRE2D_ANDROID_SDK_ROOT "$ENV{ANDROID_HOME}" CACHE PATH "" FORCE)
    elseif(DEFINED ENV{ANDROID_SDK_ROOT} AND NOT "$ENV{ANDROID_SDK_ROOT}" STREQUAL "")
        set(FIRE2D_ANDROID_SDK_ROOT "$ENV{ANDROID_SDK_ROOT}" CACHE PATH "" FORCE)
    elseif(CMAKE_HOST_WIN32 AND DEFINED ENV{LOCALAPPDATA})
        set(FIRE2D_ANDROID_SDK_ROOT "$ENV{LOCALAPPDATA}/Android/Sdk" CACHE PATH "" FORCE)
    endif()
endif()

set(_FIRE2D_ANDROID_MODULE_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(_fire2d_android_latest_directory parent out)
    file(GLOB children LIST_DIRECTORIES true "${parent}/*")
    set(directories)
    foreach(child IN LISTS children)
        if(IS_DIRECTORY "${child}")
            list(APPEND directories "${child}")
        endif()
    endforeach()
    if(NOT directories)
        set(${out} "" PARENT_SCOPE)
        return()
    endif()
    list(SORT directories COMPARE NATURAL ORDER DESCENDING)
    list(GET directories 0 latest)
    set(${out} "${latest}" PARENT_SCOPE)
endfunction()

function(fire2d_add_android_apk)
    cmake_parse_arguments(APK "JAVA_HOST" "TARGET;PACKAGE_NAME;LABEL;VERSION_CODE;VERSION_NAME"
                          "ASSETS;PLUGIN_SOURCES;PLUGIN_CLASSES" ${ARGN})
    if(NOT ANDROID)
        message(FATAL_ERROR "fire2d_add_android_apk requires the Android toolchain")
    endif()
    if(NOT APK_TARGET OR NOT APK_PACKAGE_NAME)
        message(FATAL_ERROR "fire2d_add_android_apk: TARGET and PACKAGE_NAME are required")
    endif()
    if(NOT TARGET ${APK_TARGET})
        message(FATAL_ERROR "fire2d_add_android_apk: unknown target ${APK_TARGET}")
    endif()
    get_target_property(_type ${APK_TARGET} TYPE)
    if(NOT _type STREQUAL "SHARED_LIBRARY")
        message(FATAL_ERROR "fire2d_add_android_apk: ${APK_TARGET} must be a SHARED library")
    endif()
    set(_glue "${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c")
    target_sources(${APK_TARGET} PRIVATE "${_glue}")
    target_include_directories(${APK_TARGET} PRIVATE "${ANDROID_NDK}/sources/android/native_app_glue")
    set_source_files_properties("${_glue}" PROPERTIES COMPILE_OPTIONS "-w")
    if(NOT FIRE2D_ANDROID_SDK_ROOT OR NOT IS_DIRECTORY "${FIRE2D_ANDROID_SDK_ROOT}")
        message(FATAL_ERROR "Android SDK not found; set FIRE2D_ANDROID_SDK_ROOT")
    endif()

    _fire2d_android_latest_directory("${FIRE2D_ANDROID_SDK_ROOT}/build-tools" _build_tools)
    _fire2d_android_latest_directory("${FIRE2D_ANDROID_SDK_ROOT}/platforms" _platform)
    if(NOT _build_tools OR NOT _platform)
        message(FATAL_ERROR "Android SDK needs at least one build-tools and platforms package")
    endif()

    find_program(FIRE2D_AAPT2 NAMES aapt2.exe aapt2 PATHS "${_build_tools}" NO_DEFAULT_PATH REQUIRED)
    find_program(FIRE2D_AAPT NAMES aapt.exe aapt PATHS "${_build_tools}" NO_DEFAULT_PATH REQUIRED)
    find_program(FIRE2D_ZIPALIGN NAMES zipalign.exe zipalign PATHS "${_build_tools}" NO_DEFAULT_PATH REQUIRED)
    find_program(FIRE2D_APKSIGNER NAMES apksigner.bat apksigner PATHS "${_build_tools}" NO_DEFAULT_PATH REQUIRED)
    find_program(FIRE2D_KEYTOOL NAMES keytool.exe keytool REQUIRED)

    get_target_property(_name ${APK_TARGET} OUTPUT_NAME)
    if(NOT _name)
        set(_name "${APK_TARGET}")
    endif()
    if(NOT APK_LABEL)
        set(APK_LABEL "${_name}")
    endif()
    if(NOT APK_VERSION_CODE)
        set(APK_VERSION_CODE 1)
    endif()
    if(NOT APK_VERSION_NAME)
        set(APK_VERSION_NAME "0.1.0")
    endif()

    set(FIRE2D_ANDROID_PACKAGE_NAME "${APK_PACKAGE_NAME}")
    set(FIRE2D_ANDROID_VERSION_CODE "${APK_VERSION_CODE}")
    set(FIRE2D_ANDROID_VERSION_NAME "${APK_VERSION_NAME}")
    set(FIRE2D_ANDROID_LABEL "${APK_LABEL}")
    set(FIRE2D_ANDROID_LIB_NAME "${_name}")
    if(APK_JAVA_HOST OR APK_PLUGIN_SOURCES OR APK_PLUGIN_CLASSES)
        set(FIRE2D_ANDROID_HAS_CODE "true")
        set(FIRE2D_ANDROID_ACTIVITY_NAME "com.fire2d.engine.Fire2DActivity")
    else()
        set(FIRE2D_ANDROID_HAS_CODE "false")
        set(FIRE2D_ANDROID_ACTIVITY_NAME "android.app.NativeActivity")
    endif()
    set(FIRE2D_ANDROID_PLUGIN_METADATA "")
    if(APK_PLUGIN_CLASSES)
        list(JOIN APK_PLUGIN_CLASSES ";" _plugin_classes)
        set(FIRE2D_ANDROID_PLUGIN_METADATA
            "<meta-data android:name=\"com.fire2d.engine.plugins\" android:value=\"${_plugin_classes}\" />")
    endif()
    string(REGEX REPLACE "^android-" "" FIRE2D_ANDROID_MIN_SDK "${ANDROID_PLATFORM}")
    get_filename_component(_platform_name "${_platform}" NAME)
    string(REGEX REPLACE "^android-" "" FIRE2D_ANDROID_TARGET_SDK "${_platform_name}")

    set(_work "${CMAKE_CURRENT_BINARY_DIR}/android-apk")
    set(_manifest "${_work}/AndroidManifest.xml")
    set(_stage "${_work}/stage")
    set(_unsigned "${_work}/${_name}.unsigned.apk")
    set(_aligned "${_work}/${_name}.aligned.apk")
    set(_keystore "${_work}/debug.keystore")
    set(_apk "${CMAKE_BINARY_DIR}/bin/${_name}.apk")
    file(MAKE_DIRECTORY "${_work}" "${_stage}")
    configure_file("${_FIRE2D_ANDROID_MODULE_DIR}/templates/AndroidManifest.xml.in"
                   "${_manifest}" @ONLY)

    add_custom_command(OUTPUT "${_keystore}"
        COMMAND ${FIRE2D_KEYTOOL} -genkeypair -noprompt
                -keystore "${_keystore}" -storepass android -keypass android
                -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000
                -dname "CN=Android Debug,O=Android,C=US"
        COMMENT "Android: create local debug signing key"
        VERBATIM)

    set(_plugin_commands)
    set(_plugin_deps)
    if(FIRE2D_ANDROID_HAS_CODE)
        find_program(FIRE2D_JAVAC NAMES javac.exe javac REQUIRED)
        find_program(FIRE2D_JAR NAMES jar.exe jar REQUIRED)
        find_program(FIRE2D_D8 NAMES d8.bat d8 PATHS "${_build_tools}" NO_DEFAULT_PATH REQUIRED)

        get_filename_component(_source_root "${_FIRE2D_ANDROID_MODULE_DIR}/.." ABSOLUTE)
        set(_java_sources ${APK_PLUGIN_SOURCES}
            "${_source_root}/android/src/com/fire2d/engine/Fire2DPlugin.java"
            "${_source_root}/android/src/com/fire2d/engine/Fire2DPluginManager.java"
            "${_source_root}/android/src/com/fire2d/engine/Fire2DActivity.java")
        set(_expanded_java_sources)
        foreach(_source IN LISTS _java_sources)
            if(IS_DIRECTORY "${_source}")
                file(GLOB_RECURSE _nested LIST_DIRECTORIES FALSE "${_source}/*.java")
                list(APPEND _expanded_java_sources ${_nested})
            else()
                list(APPEND _expanded_java_sources "${_source}")
            endif()
        endforeach()
        list(REMOVE_DUPLICATES _expanded_java_sources)

        set(_classes "${_work}/java-classes")
        set(_classes_jar "${_work}/classes.jar")
        set(_dex_dir "${_work}/dex")
        set(_dex "${_dex_dir}/classes.dex")
        add_custom_command(OUTPUT "${_dex}"
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${_classes}" "${_dex_dir}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_classes}" "${_dex_dir}"
            COMMAND ${FIRE2D_JAVAC} -encoding UTF-8 -source 8 -target 8
                    -bootclasspath "${_platform}/android.jar"
                    -d "${_classes}" ${_expanded_java_sources}
            COMMAND ${FIRE2D_JAR} --create --file "${_classes_jar}" -C "${_classes}" .
            COMMAND ${FIRE2D_D8} --min-api "${FIRE2D_ANDROID_MIN_SDK}"
                    --lib "${_platform}/android.jar" --output "${_dex_dir}" "${_classes_jar}"
            DEPENDS ${_expanded_java_sources}
            COMMENT "Android: compile Java plugins → classes.dex"
            VERBATIM)
        list(APPEND _plugin_commands
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_dex}" "${_stage}/classes.dex"
            COMMAND ${FIRE2D_AAPT} add "${_unsigned}" classes.dex)
        list(APPEND _plugin_deps "${_dex}")
    endif()

    get_target_property(_pack_output ${APK_TARGET} FIRE2D_PACK_OUTPUT)
    if(_pack_output)
        list(APPEND APK_ASSETS "${_pack_output}")
    endif()
    set(_asset_commands)
    set(_asset_link_args)
    if(APK_ASSETS)
        list(APPEND _asset_commands
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${_stage}/assets")
        foreach(_asset IN LISTS APK_ASSETS)
            get_filename_component(_asset_name "${_asset}" NAME)
            if(IS_DIRECTORY "${_asset}")
                list(APPEND _asset_commands
                    COMMAND ${CMAKE_COMMAND} -E copy_directory "${_asset}"
                            "${_stage}/assets/${_asset_name}")
            else()
                list(APPEND _asset_commands
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_asset}"
                            "${_stage}/assets/${_asset_name}")
            endif()
        endforeach()
        set(_asset_link_args -A "${_stage}/assets")
    endif()

    add_custom_command(OUTPUT "${_apk}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_stage}/lib/${ANDROID_ABI}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:${APK_TARGET}>"
                "${_stage}/lib/${ANDROID_ABI}/$<TARGET_FILE_NAME:${APK_TARGET}>"
        ${_asset_commands}
        COMMAND ${FIRE2D_AAPT2} link --manifest "${_manifest}"
                -I "${_platform}/android.jar" ${_asset_link_args} -o "${_unsigned}"
        COMMAND ${FIRE2D_AAPT} add "${_unsigned}"
                "lib/${ANDROID_ABI}/$<TARGET_FILE_NAME:${APK_TARGET}>"
        ${_plugin_commands}
        COMMAND ${FIRE2D_ZIPALIGN} -f 4 "${_unsigned}" "${_aligned}"
        COMMAND ${CMAKE_COMMAND} -E rm -f "${_apk}"
        COMMAND ${FIRE2D_APKSIGNER} sign --ks "${_keystore}"
                --ks-pass pass:android --key-pass pass:android
                --out "${_apk}" "${_aligned}"
        DEPENDS ${APK_TARGET} "${_manifest}" "${_keystore}" ${APK_ASSETS} ${_plugin_deps}
        WORKING_DIRECTORY "${_stage}"
        COMMENT "Android: package ${_name}.apk (${ANDROID_ABI})"
        VERBATIM)
    add_custom_target(${APK_TARGET}_apk ALL DEPENDS "${_apk}")
    set_property(TARGET ${APK_TARGET} PROPERTY FIRE2D_ANDROID_APK "${_apk}")
endfunction()
