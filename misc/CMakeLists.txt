# Find all .sh files in the current directory
file(GLOB SHELL_SCRIPTS "${CMAKE_CURRENT_SOURCE_DIR}/*.sh")

# Copy shell scripts to the binary directory
file(COPY ${SHELL_SCRIPTS} DESTINATION ${CMAKE_BINARY_DIR})

