set(TURBOTOOT_EMBED_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/embed_resources_script.cmake")

# turbotoot_embed_resources(<target> BASE_DIR <dir> FILES <path>...)
#
# Compiles the files (paths relative to BASE_DIR) into <target> as byte arrays
# and defines turbotoot::resources::all() returning them, keyed by those
# relative paths. The generated source is rebuilt whenever an input changes.
function(turbotoot_embed_resources target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "BASE_DIR" "FILES")
  set(output "${CMAKE_CURRENT_BINARY_DIR}/${target}_resources.cpp")
  set(inputs)
  foreach (file IN LISTS arg_FILES)
    list(APPEND inputs "${arg_BASE_DIR}/${file}")
  endforeach ()
  list(JOIN arg_FILES "|" files)
  add_custom_command(
    OUTPUT "${output}"
    COMMAND "${CMAKE_COMMAND}"
      "-DBASE_DIR=${arg_BASE_DIR}" "-DFILES=${files}" "-DOUTPUT=${output}"
      -P "${TURBOTOOT_EMBED_SCRIPT}"
    DEPENDS ${inputs} "${TURBOTOOT_EMBED_SCRIPT}"
    COMMENT "Embedding resources into ${target}"
    VERBATIM)
  target_sources(${target} PRIVATE "${output}")
endfunction()
