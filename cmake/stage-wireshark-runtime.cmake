# SPDX-License-Identifier: GPL-2.0-or-later
# Cross-platform staging helper run during build to expose Wireshark's
# dumpcap, runtime data files (coloring_rules.jsonc, wka, dfilters, ...),
# and (on Windows) runtime DLLs alongside wstui in `${DEST_RUN_DIR}`.

if(NOT DEST_RUN_DIR)
    message(FATAL_ERROR "DEST_RUN_DIR is required")
endif()

file(MAKE_DIRECTORY "${DEST_RUN_DIR}")

if(WIN32)
    if(WS_DUMPCAP_FILE AND EXISTS "${WS_DUMPCAP_FILE}")
        get_filename_component(_dumpcap_name "${WS_DUMPCAP_FILE}" NAME)
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${WS_DUMPCAP_FILE}" "${DEST_RUN_DIR}/${_dumpcap_name}"
            RESULT_VARIABLE _rc
        )
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "Failed to copy ${WS_DUMPCAP_FILE} to ${DEST_RUN_DIR}")
        endif()
    endif()

    if(WS_RUNTIME_DIR AND IS_DIRECTORY "${WS_RUNTIME_DIR}")
        file(GLOB _ws_dlls "${WS_RUNTIME_DIR}/*.dll")
        foreach(_dll IN LISTS _ws_dlls)
            get_filename_component(_dll_name "${_dll}" NAME)
            execute_process(
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${_dll}" "${DEST_RUN_DIR}/${_dll_name}"
                RESULT_VARIABLE _rc
            )
            if(NOT _rc EQUAL 0)
                message(FATAL_ERROR "Failed to copy ${_dll} to ${DEST_RUN_DIR}")
            endif()
        endforeach()
    endif()

    if(WS_DATA_DIR AND IS_DIRECTORY "${WS_DATA_DIR}")
        set(_dest_data "${DEST_RUN_DIR}/share/wireshark")
        file(MAKE_DIRECTORY "${_dest_data}")
        foreach(_entry IN ITEMS
            coloring_rules.jsonc colorfilters wka cfilters dfilters dmacros
            smi_modules ipmap.html diameter dtds json profiles protobuf
            qualcomm radius tpncp trdp wimaxasncp
        )
            if(EXISTS "${WS_DATA_DIR}/${_entry}")
                if(IS_DIRECTORY "${WS_DATA_DIR}/${_entry}")
                    execute_process(
                        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                            "${WS_DATA_DIR}/${_entry}" "${_dest_data}/${_entry}"
                    )
                else()
                    execute_process(
                        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                            "${WS_DATA_DIR}/${_entry}" "${_dest_data}/${_entry}"
                    )
                endif()
            endif()
        endforeach()
    endif()
else()
    if(WS_DUMPCAP_FILE AND EXISTS "${WS_DUMPCAP_FILE}")
        get_filename_component(_dumpcap_name "${WS_DUMPCAP_FILE}" NAME)
        file(REMOVE "${DEST_RUN_DIR}/${_dumpcap_name}")
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E create_symlink
                "${WS_DUMPCAP_FILE}" "${DEST_RUN_DIR}/${_dumpcap_name}"
            RESULT_VARIABLE _rc
        )
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "Failed to symlink ${WS_DUMPCAP_FILE} -> ${DEST_RUN_DIR}/${_dumpcap_name}")
        endif()
    endif()

    if(WS_DATA_DIR AND IS_DIRECTORY "${WS_DATA_DIR}")
        file(MAKE_DIRECTORY "${DEST_RUN_DIR}/share")
        if(IS_SYMLINK "${DEST_RUN_DIR}/share/wireshark")
            file(REMOVE "${DEST_RUN_DIR}/share/wireshark")
        elseif(IS_DIRECTORY "${DEST_RUN_DIR}/share/wireshark")
            file(REMOVE_RECURSE "${DEST_RUN_DIR}/share/wireshark")
        endif()
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E create_symlink
                "${WS_DATA_DIR}" "${DEST_RUN_DIR}/share/wireshark"
            RESULT_VARIABLE _rc
        )
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "Failed to symlink ${WS_DATA_DIR} -> ${DEST_RUN_DIR}/share/wireshark")
        endif()
    endif()
endif()
