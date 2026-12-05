# The build's own tools, written in Go (tools/): programs the build runs on
# the build machine, each built into <build>/tools with the go command.  They
# use the standard library only, so building them needs no network.

# The oldest Go that builds them: tools/go.mod's go line.
file(STRINGS "${PROJECT_SOURCE_DIR}/tools/go.mod" go_line REGEX "^go [0-9.]+$")
string(REGEX REPLACE "^go " "" M59_GO_MINIMUM "${go_line}")
set(M59_TOOLS_DIR "${PROJECT_BINARY_DIR}/tools")

find_program(M59_GO_EXECUTABLE go DOC "The go command, which builds the build's own tools")
if (NOT M59_GO_EXECUTABLE)
  message(FATAL_ERROR "Go ${M59_GO_MINIMUM} or later is needed to build the build's own tools (tools/), and there is "
    "no go command in PATH.  Install it from the system's packages or https://go.dev/dl/, or set M59_GO_EXECUTABLE.")
endif()

# The go command as the build runs it: the toolchain that is installed, never
# a downloaded one; for the build machine, whatever the build is for; and with
# its caches in the build tree, which a sandboxed build can write.
set(M59_GO "${CMAKE_COMMAND}" -E env GOTOOLCHAIN=local GOENV=off GOFLAGS= GOWORK=off GOPROXY=off GOOS= GOARCH=
  CGO_ENABLED=0 "GOCACHE=${M59_TOOLS_DIR}/.cache" "GOMODCACHE=${M59_TOOLS_DIR}/.modcache" "${M59_GO_EXECUTABLE}")

execute_process(COMMAND ${M59_GO} env GOVERSION OUTPUT_VARIABLE go_version ERROR_VARIABLE go_error
  RESULT_VARIABLE go_result OUTPUT_STRIP_TRAILING_WHITESPACE)
if (NOT go_result EQUAL 0 OR NOT go_version MATCHES "go([0-9]+\\.[0-9]+(\\.[0-9]+)?)")
  message(FATAL_ERROR "${M59_GO_EXECUTABLE} doesn't say its version (go env GOVERSION): ${go_version}${go_error}")
endif()
if (CMAKE_MATCH_1 VERSION_LESS M59_GO_MINIMUM)
  message(FATAL_ERROR "Go ${M59_GO_MINIMUM} or later is needed to build the build's own tools (tools/); "
    "${M59_GO_EXECUTABLE} is ${CMAKE_MATCH_1}.  Install a newer one from https://go.dev/dl/, or set "
    "M59_GO_EXECUTABLE to one.")
endif()
message(STATUS "Found Go: ${M59_GO_EXECUTABLE} (found version \"${CMAKE_MATCH_1}\")")

# m59_go_tool(<name>): builds tools/cmd/<name> as ${M59_TOOLS_DIR}/<name>,
# again when the tools' sources change.  A command that runs the tool depends
# on the target m59_tool_<name> and on the program's file, which only changes
# when the program does: an edit to code the tool doesn't use rebuilds nothing
# else.
function(m59_go_tool name)
  set(tool "${M59_TOOLS_DIR}/${name}")
  set(built "${M59_TOOLS_DIR}/.built/${name}")
  file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/tools/cmd/${name}/*.go"
       "${PROJECT_SOURCE_DIR}/tools/internal/*.go")
  list(FILTER sources EXCLUDE REGEX "_test\\.go$")
  add_custom_command(OUTPUT "${tool}"
    # No version control stamp: the tools don't report one, and reading it fails
    # where the checkout isn't the building user's own (a container).
    COMMAND ${M59_GO} build -trimpath -buildvcs=false -o "${built}" "./cmd/${name}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${built}" "${tool}"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tools"
    DEPENDS "${PROJECT_SOURCE_DIR}/tools/go.mod" ${sources}
    COMMENT "Building the ${name} tool"
    VERBATIM)
  add_custom_target(m59_tool_${name} DEPENDS "${tool}")
endfunction()

m59_go_tool(rcprep)       # resource scripts, for wrc (M59Resources.cmake)
m59_go_tool(defexports)   # the modules' export tables
m59_go_tool(icon)         # the app icon; packaging/linux/install.sh runs it too
