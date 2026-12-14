nacar_module(NAME base-async SOURCES executor.cc manual-executor.cc thread-pool.cc task.cc task-scope.cc DEPENDS nacar::base-error Threads::Threads)
