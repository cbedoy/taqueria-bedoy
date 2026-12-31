# taqueria_add_plugin(<Target> CODE <4 chars> DESCRIPTION <text> [juce_add_plugin options...])
#
# Builds AU, VST3 and Standalone versions of a plugin, plus <Target>Check: a small
# program that exercises the plugin and exports its documentation for the website.
function(taqueria_add_plugin target)
    cmake_parse_arguments(ARG "" "CODE;DESCRIPTION" "" ${ARGN})
    string(TOLOWER "${target}" slug)

    juce_add_plugin(${target}
        PRODUCT_NAME "${target}"
        COMPANY_NAME "Bedoy"
        COMPANY_WEBSITE "https://github.com/cbedoy"
        COMPANY_COPYRIGHT "Copyright (c) 2026 Carlos Cervantes Bedoy"
        BUNDLE_ID "io.github.cbedoy.taqueria.${slug}"
        PLUGIN_MANUFACTURER_CODE Bdoy
        PLUGIN_CODE ${ARG_CODE}
        DESCRIPTION "${ARG_DESCRIPTION}"
        FORMATS AU VST3 Standalone
        COPY_PLUGIN_AFTER_BUILD ${TAQUERIA_INSTALL}
        ${ARG_UNPARSED_ARGUMENTS})

    target_sources(${target} PRIVATE
        Plugin.cpp
        "${PROJECT_SOURCE_DIR}/shared/plugin/ProcessorBase.cpp"
        "${PROJECT_SOURCE_DIR}/shared/plugin/Editor.cpp")
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/shared")
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(${target}
        PRIVATE juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    # The check links the plugin's own code, so it borrows its include paths and
    # definitions rather than compiling the JUCE modules a second time.
    set(check ${target}Check)
    add_executable(${check} "${PROJECT_SOURCE_DIR}/tests/PluginCheck.cpp")
    target_link_libraries(${check} PRIVATE ${target})
    target_include_directories(${check} PRIVATE $<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES>)
    target_compile_definitions(${check} PRIVATE $<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>)
    add_test(NAME ${target}.plugin COMMAND ${check})
endfunction()
