# Findhiredis.cmake - CMake module to find hiredis library
# This is a workaround for Arch Linux where hiredis doesn't provide CMake config files

find_library(HIREDIS_LIBRARY
  NAMES hiredis
  PATHS
    /usr/lib
    /usr/local/lib
    /lib
)

find_path(HIREDIS_INCLUDE_DIR
  NAMES hiredis/hiredis.h
  PATHS
    /usr/include
    /usr/local/include
)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(hiredis
  FOUND_VAR HIREDIS_FOUND
  REQUIRED_VARS HIREDIS_LIBRARY HIREDIS_INCLUDE_DIR
)

if(HIREDIS_FOUND AND NOT TARGET hiredis::hiredis)
  add_library(hiredis::hiredis SHARED IMPORTED)
  set_target_properties(hiredis::hiredis PROPERTIES
    IMPORTED_LOCATION "${HIREDIS_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${HIREDIS_INCLUDE_DIR}"
  )
endif()

mark_as_advanced(HIREDIS_LIBRARY HIREDIS_INCLUDE_DIR)

