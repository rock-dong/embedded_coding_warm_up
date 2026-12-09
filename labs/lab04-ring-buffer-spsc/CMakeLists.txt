find_package(Threads REQUIRED)

lab_add_executable(lab04_ring_buffer_spsc
  src/main.c
  src/ringbuf.c
  src/spsc.c)
target_link_libraries(lab04_ring_buffer_spsc PRIVATE Threads::Threads)
