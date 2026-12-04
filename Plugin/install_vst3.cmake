#
# Copy the built VST3 or AU bundle into the user plugin folder without failing the build
# if a DAW is holding the previous binary open. Invoked with -DSRC= and -DDST=.
#
if(NOT EXISTS "${SRC}")
    message(STATUS "Atlantis: nothing to install - ${SRC} does not exist")
    return()
endif()

file(MAKE_DIRECTORY "${DST}")
get_filename_component(BUNDLE "${SRC}" NAME)

foreach(OLD_NAME "VirtualS950.vst3" "Mz950 Headless.vst3" "Mz950 Headless.component")
    if(EXISTS "${DST}/${OLD_NAME}" AND NOT BUNDLE STREQUAL "${OLD_NAME}")
        file(REMOVE_RECURSE "${DST}/${OLD_NAME}")
        if(NOT EXISTS "${DST}/${OLD_NAME}")
            message(STATUS "Atlantis: removed legacy ${OLD_NAME} from ${DST}")
        endif()
    endif()
endforeach()

if(EXISTS "${DST}/${BUNDLE}")
    file(REMOVE_RECURSE "${DST}/${BUNDLE}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${SRC}" "${DST}/${BUNDLE}"
    RESULT_VARIABLE COPY_RESULT
    ERROR_VARIABLE  COPY_ERROR
    OUTPUT_QUIET)

if(COPY_RESULT EQUAL 0)
    message(STATUS "Atlantis: installed to ${DST}/${BUNDLE}")
else()
    message(STATUS "")
    message(STATUS "  Atlantis: the plugin BUILT but could not be INSTALLED.")
    message(STATUS "  Your host may have the old copy loaded and open.")
    message(STATUS "  Close the DAW and build again.")
    message(STATUS "    wanted: ${DST}/${BUNDLE}")
    message(STATUS "")
endif()
