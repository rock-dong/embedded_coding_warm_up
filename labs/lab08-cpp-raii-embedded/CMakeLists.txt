option(EMBEDDED_NO_EXCEPTIONS "Build lab08 with -fno-exceptions -fno-rtti (typical bare-metal C++ profile)" OFF)

lab_add_executable(lab08_cpp_raii_embedded
  src/main.cpp
  src/alloc_counter.cpp)

if(EMBEDDED_NO_EXCEPTIONS)
  target_compile_options(lab08_cpp_raii_embedded PRIVATE -fno-exceptions -fno-rtti)
endif()
