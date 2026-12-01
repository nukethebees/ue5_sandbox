set(IOJ_RELEASE_VERSION "0.1.0" CACHE STRING "Isle of Jebbers installer version")

install(SCRIPT "${verify_script}" COMPONENT Game EXCLUDE_FROM_ALL)
install(DIRECTORY "${IOJ_GAME_ARCHIVE_DIRECTORY}/"
  DESTINATION .
  COMPONENT Game EXCLUDE_FROM_ALL
  PATTERN "*.pdb" EXCLUDE
  PATTERN "*.lib" EXCLUDE
  PATTERN "*.exp" EXCLUDE
  PATTERN "Manifest_*_Win64.txt" EXCLUDE
  PATTERN "vc_redist.arm64.exe" EXCLUDE
  PATTERN "vc_redist.x64.exe" EXCLUDE
  PATTERN "Saved" EXCLUDE
)

set(CPACK_GENERATOR NSIS)
set(CPACK_PACKAGE_NAME "Isle of Jebbers")
set(CPACK_PACKAGE_VENDOR NukeTheBees)
set(CPACK_PACKAGE_VERSION "${IOJ_RELEASE_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "IOJ-${IOJ_RELEASE_VERSION}-Win64-Setup")
set(CPACK_PACKAGE_DIRECTORY "${IOJ_GAME_CONFIGURATION_ROOT}/installer")
list(APPEND CPACK_POST_BUILD_SCRIPTS "${CMAKE_CURRENT_LIST_DIR}/copy_packages_to_dist.cmake")
set(CPACK_VERBATIM_VARIABLES ON)
set(CPACK_MONOLITHIC_INSTALL ON)
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};${PROJECT_NAME};Game;/")
set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "NukeTheBees.IOJ")
set(CPACK_PACKAGE_INSTALL_DIRECTORY [[NukeTheBees\IOJ]])
set(CPACK_NSIS_INSTALL_ROOT "$PROGRAMFILES64")
set(CPACK_NSIS_DISPLAY_NAME "${CPACK_PACKAGE_NAME}")
set(CPACK_NSIS_PACKAGE_NAME "${CPACK_PACKAGE_NAME}")
set(CPACK_NSIS_MENU_LINKS "Sandbox/Binaries/Win64/ioj.exe" "${CPACK_PACKAGE_NAME}")
set(CPACK_NSIS_INSTALLED_ICON_NAME [[Sandbox\Binaries\Win64\ioj.exe]])
set(CPACK_NSIS_IGNORE_LICENSE_PAGE ON)
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
set(redist_executable "${IOJ_GAME_ARCHIVE_DIRECTORY}/Engine/Extras/Redist/en-us/vc_redist.x64.exe")
cmake_path(NATIVE_PATH redist_executable redist_executable)
set(CPACK_NSIS_DEFINES "!define IOJ_REDIST \"${redist_executable}\"")
set(redist_script "${CMAKE_CURRENT_LIST_DIR}/vc_redist.nsh")
cmake_path(NATIVE_PATH redist_script redist_script)
set(CPACK_NSIS_EXTRA_PREINSTALL_COMMANDS "!include \"${redist_script}\"")
include(CPack)

add_custom_target(shipping-installer
  COMMAND "${CMAKE_CPACK_COMMAND}" --config "${CPACK_OUTPUT_CONFIG_FILE}"
  DEPENDS game-package-tools-host
  COMMENT "Creating the Isle of Jebbers Win64 installer"
  USES_TERMINAL
  VERBATIM
)
