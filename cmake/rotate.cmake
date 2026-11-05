if(NOT ARCTIC_TAG)
    string(RANDOM LENGTH 6 ALPHABET "abcdefghijklmnopqrstuvwxyz0123456789" ARCTIC_TAG)
endif()
set(ARCTIC_EXPORT "R${ARCTIC_TAG}")
configure_file("${CMAKE_CURRENT_LIST_DIR}/BuildId.h.in"
               "${CMAKE_CURRENT_BINARY_DIR}/generated/BuildId.h" @ONLY)
configure_file("${CMAKE_CURRENT_LIST_DIR}/arctic.def.in"
               "${CMAKE_CURRENT_BINARY_DIR}/generated/arctic.def" @ONLY)
message(STATUS "arctic build tag: ${ARCTIC_TAG}")
