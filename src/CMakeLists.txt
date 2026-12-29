set(LIBRARY_NAME "arena")

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(LIBRARY_BASE_PATH "${CMAKE_CURRENT_SOURCE_DIR}")

configure_file(
 "${LIBRARY_BASE_PATH}/arena/version.h.in"
 "${CMAKE_CURRENT_BINARY_DIR}/arena/version.h"
 @ONLY
)

set(LIBRARY_PUBLIC_SRC
 "${LIBRARY_BASE_PATH}/arena/arena.c"
)

set(LIBRARY_PUBLIC_HEADERS
 "${LIBRARY_BASE_PATH}/arena/arena.h"
 "${CMAKE_CURRENT_BINARY_DIR}/arena/version.h"
)

add_library (
 ${LIBRARY_NAME} SHARED ${LIBRARY_PUBLIC_SRC}
)

add_library (
 ${LIBRARY_NAME}_static STATIC ${LIBRARY_PUBLIC_SRC}
)

# The same names that find_package(arena) provides
add_library(${LIBRARY_NAME}::${LIBRARY_NAME} ALIAS ${LIBRARY_NAME})
add_library(${LIBRARY_NAME}::${LIBRARY_NAME}_static ALIAS ${LIBRARY_NAME}_static)

foreach(target ${LIBRARY_NAME} ${LIBRARY_NAME}_static)
  target_include_directories(${target} PUBLIC
   "$<BUILD_INTERFACE:${LIBRARY_BASE_PATH}>"
   "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>"
   "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
  )
  set_target_properties(
   ${target} PROPERTIES
   PUBLIC_HEADER  "${LIBRARY_PUBLIC_HEADERS}"
  )
endforeach()

# While the major version is 0, a minor release may break the ABI. This matches the
# SameMinorVersion compatibility of the CMake package.
set_target_properties(
 ${LIBRARY_NAME} PROPERTIES
 VERSION		${PROJECT_VERSION}
 SOVERSION	${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)

# Compiler definitions
ADD_DEFINITIONS("-g")

# Library installation directives
INSTALL (
 TARGETS ${LIBRARY_NAME} ${LIBRARY_NAME}_static
 EXPORT ${LIBRARY_NAME}Targets
 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
 LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
 ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
 PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${LIBRARY_NAME}
)

# CMake package, for find_package(arena)
set(LIBRARY_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/${LIBRARY_NAME}")

configure_package_config_file(
 "${PROJECT_SOURCE_DIR}/CMakeModules/arenaConfig.cmake.in"
 "${CMAKE_CURRENT_BINARY_DIR}/arenaConfig.cmake"
 INSTALL_DESTINATION ${LIBRARY_CMAKE_DIR}
)

write_basic_package_version_file(
 "${CMAKE_CURRENT_BINARY_DIR}/arenaConfigVersion.cmake"
 VERSION ${PROJECT_VERSION}
 COMPATIBILITY SameMinorVersion
)

install(
 EXPORT ${LIBRARY_NAME}Targets
 NAMESPACE ${LIBRARY_NAME}::
 DESTINATION ${LIBRARY_CMAKE_DIR}
)

install(
 FILES
 "${CMAKE_CURRENT_BINARY_DIR}/arenaConfig.cmake"
 "${CMAKE_CURRENT_BINARY_DIR}/arenaConfigVersion.cmake"
 DESTINATION ${LIBRARY_CMAKE_DIR}
)

# pkg-config file. Its paths are relative to its own location, so that they stay
# correct with `cmake --install --prefix`.
set(PC_DIR "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
if(IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
  set(PC_PREFIX "${CMAKE_INSTALL_PREFIX}")
else()
  file(RELATIVE_PATH PC_PREFIX "/prefix/${PC_DIR}" "/prefix")
  string(REGEX REPLACE "/$" "" PC_PREFIX "\${pcfiledir}/${PC_PREFIX}")
endif()

foreach(dir LIBDIR INCLUDEDIR)
  if(IS_ABSOLUTE "${CMAKE_INSTALL_${dir}}")
    set(PC_${dir} "${CMAKE_INSTALL_${dir}}")
  else()
    set(PC_${dir} "\${prefix}/${CMAKE_INSTALL_${dir}}")
  endif()
endforeach()

# The shared library's install name is relative to the rpath on macOS
set(PC_RPATH "")
if(APPLE)
  set(PC_RPATH "-Wl,-rpath,\${libdir} ")
endif()

configure_file(
 "${PROJECT_SOURCE_DIR}/CMakeModules/arena.pc.in"
 "${CMAKE_CURRENT_BINARY_DIR}/arena.pc"
 @ONLY
)

install(
 FILES "${CMAKE_CURRENT_BINARY_DIR}/arena.pc"
 DESTINATION ${PC_DIR}
)
