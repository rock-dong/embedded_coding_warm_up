find_package(Threads REQUIRED)

lab_add_executable(lab09_cpp_threads_sync
  src/main.cpp)
target_link_libraries(lab09_cpp_threads_sync PRIVATE Threads::Threads)
