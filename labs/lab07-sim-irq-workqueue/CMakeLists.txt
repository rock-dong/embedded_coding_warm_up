find_package(Threads REQUIRED)

lab_add_executable(lab07_sim_irq_workqueue
  src/main.c
  src/ksync.c
  src/workqueue.c
  src/irq_sim.c)
target_link_libraries(lab07_sim_irq_workqueue PRIVATE Threads::Threads)
