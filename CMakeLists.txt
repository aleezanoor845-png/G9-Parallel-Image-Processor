

cmake_minimum_required(VERSION 3.21)

project(ParallelImageProcessor
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Gui Core)
find_package(Threads REQUIRED)

qt_standard_project_setup()

add_library(image_processing
    app/src/common/image_processing.cpp
    app/src/common/image_processing.h
)

target_include_directories(image_processing
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(image_processing
    PUBLIC Qt6::Gui
)

add_library(g9_common
    app/src/common/ipc_protocol.cpp
    app/src/common/ipc_protocol.h
)

target_include_directories(g9_common
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(g9_common
    PUBLIC Qt6::Core
)

add_library(process_engine
    module1-242802/src/modules/process/process_job_runner.cpp
    module1-242802/src/modules/process/process_job_runner.h
)

target_include_directories(process_engine
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(process_engine
    PUBLIC g9_common
           Threads::Threads
)

qt_add_executable(image_worker
    module1-242802/src/modules/process/image_worker_main.cpp
)

target_link_libraries(image_worker
    PRIVATE g9_common
            image_processing
            Qt6::Core
)

qt_add_executable(parallel_image_processor
    app/src/main.cpp
    app/src/gui/main_window.cpp
    app/src/gui/main_window.h
)

target_link_libraries(parallel_image_processor
    PRIVATE Qt6::Widgets
            image_processing
            g9_common
            process_engine
)

include(CTest)

if(BUILD_TESTING)
    qt_add_executable(image_processing_tests
        tests/image_processing_tests.cpp
    )

    target_link_libraries(image_processing_tests
        PRIVATE image_processing
                Qt6::Core
    )

    add_test(
        NAME image_processing_tests
        COMMAND image_processing_tests
    )

    qt_add_executable(ipc_protocol_tests
        tests/ipc_protocol_tests.cpp
    )

    target_link_libraries(ipc_protocol_tests
        PRIVATE g9_common
                Qt6::Core
    )

    add_test(
        NAME ipc_protocol_tests
        COMMAND ipc_protocol_tests
    )

    qt_add_executable(process_engine_tests
        module1-242802/tests/process_engine_tests.cpp
    )

    target_link_libraries(process_engine_tests
        PRIVATE process_engine
                image_processing
                Qt6::Core
    )

    add_dependencies(process_engine_tests image_worker)

    add_test(
        NAME process_engine_tests
        COMMAND process_engine_tests
    )
endif()

# ---- Module 2: Thread-Pool Engine ----
add_library(thread_pool_engine
    module2-242760/src/modules/thread_pool/thread_pool.cpp
    module2-242760/src/modules/thread_pool/thread_pool.h
)

target_include_directories(thread_pool_engine
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(thread_pool_engine
    PUBLIC Threads::Threads
)

if(BUILD_TESTING)
    add_executable(thread_pool_tests
        module2-242760/tests/thread_pool_tests.cpp
    )

    target_link_libraries(thread_pool_tests
        PRIVATE thread_pool_engine
    )

    add_test(
        NAME thread_pool_tests
        COMMAND thread_pool_tests
    )
endif()

# ---- Module 2: image jobs on the thread pool ----

add_library(thread_pool_image_runner
    module2-242760/src/modules/thread_pool/image_batch_runner.cpp
)

target_include_directories(thread_pool_image_runner PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(thread_pool_image_runner PUBLIC
    thread_pool_engine
    g9_common
    image_processing
)

if(BUILD_TESTING)
    add_executable(thread_pool_image_tests
        module2-242760/tests/thread_pool_image_tests.cpp
    )

    target_link_libraries(thread_pool_image_tests PRIVATE
        thread_pool_image_runner
        Qt6::Core
        Qt6::Gui
    )

    add_test(NAME thread_pool_image_tests
             COMMAND thread_pool_image_tests)
endif()

# ---- Module 2: thread pool performance benchmark ----

add_executable(thread_pool_benchmark
    module2-242760/benchmarks/thread_pool_benchmark.cpp
)

target_link_libraries(thread_pool_benchmark PRIVATE
    thread_pool_image_runner
    Qt6::Core
    Qt6::Gui
)


# ---- Module 2: metadata helper and IPC ----

add_executable(metadata_worker
    module2-242760/src/modules/thread_pool/metadata_worker_main.cpp
)

target_link_libraries(metadata_worker PRIVATE
    Qt6::Core
    Qt6::Gui
)

add_library(thread_pool_metadata
    module2-242760/src/modules/thread_pool/metadata_runner.cpp
)

target_include_directories(thread_pool_metadata PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(thread_pool_metadata PUBLIC
    Qt6::Core
)

if(BUILD_TESTING)
    add_executable(thread_pool_ipc_tests
        module2-242760/tests/thread_pool_ipc_tests.cpp
    )

    target_link_libraries(thread_pool_ipc_tests PRIVATE
        thread_pool_metadata
        Qt6::Core
        Qt6::Gui
    )

    add_dependencies(thread_pool_ipc_tests metadata_worker)

    add_test(NAME thread_pool_ipc_tests
             COMMAND thread_pool_ipc_tests)
endif()


# ---- Module 2: signal handling ----

add_library(thread_pool_signals
    module2-242760/src/modules/thread_pool/signal_controller.cpp
)

target_include_directories(thread_pool_signals PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

if(BUILD_TESTING)
    add_executable(thread_pool_signal_tests
        module2-242760/tests/thread_pool_signal_tests.cpp
    )

    target_link_libraries(thread_pool_signal_tests PRIVATE
        thread_pool_engine
        thread_pool_signals
        Threads::Threads
    )

    add_test(NAME thread_pool_signal_tests
             COMMAND thread_pool_signal_tests)

    set_tests_properties(thread_pool_signal_tests
        PROPERTIES TIMEOUT 15
    )
endif()


# ---- Module 2: Qt GUI integration ----

target_sources(parallel_image_processor PRIVATE
    module2-242760/src/gui/thread_pool_panel.h
    module2-242760/src/gui/thread_pool_panel.cpp
)

target_link_libraries(parallel_image_processor PRIVATE
    thread_pool_image_runner
    thread_pool_metadata
    thread_pool_signals
)

add_dependencies(parallel_image_processor metadata_worker)

# ---- Module 1: Process Scheduler ----

add_library(process_scheduler STATIC
    module1-242802/src/modules/process/process_scheduler.cpp
    module1-242802/src/modules/process/process_scheduler.h
)

target_include_directories(process_scheduler PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(process_scheduler PUBLIC
    process_engine
    g9_common
    Qt6::Core
    Qt6::Gui
    Threads::Threads
)

if(BUILD_TESTING)

    add_executable(process_scheduler_tests
        module1-242802/tests/process_scheduler_tests.cpp
    )

    target_link_libraries(process_scheduler_tests PRIVATE
        process_scheduler
        Qt6::Core
        Qt6::Gui
    )

    add_dependencies(process_scheduler_tests image_worker)

    add_test(
        NAME process_scheduler_tests
        COMMAND process_scheduler_tests
    )

    set_tests_properties(
        process_scheduler_tests
        PROPERTIES TIMEOUT 60
    )

endif()

# ---- Module 1: Process Signal Handling ----

add_library(process_signals STATIC
    module1-242802/src/modules/process/process_signals.cpp
    module1-242802/src/modules/process/process_signals.h
)

target_include_directories(process_signals PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(process_signals PUBLIC
    Threads::Threads
)

if(BUILD_TESTING)

    add_executable(process_signal_tests
        module1-242802/tests/process_signal_tests.cpp
    )

    target_link_libraries(process_signal_tests PRIVATE
        process_signals
        Threads::Threads
    )

    add_test(
        NAME process_signal_tests
        COMMAND process_signal_tests
    )

    set_tests_properties(
        process_signal_tests
        PROPERTIES TIMEOUT 15
    )

endif()


# ---- Process Scheduler Signal Integration ----

target_link_libraries(process_scheduler PUBLIC
    process_signals
)


# ---- Module 1: Process Scheduler Benchmark ----

add_executable(process_scheduler_benchmark
    module1-242802/benchmarks/process_scheduler_benchmark.cpp
)

target_link_libraries(process_scheduler_benchmark PRIVATE
    process_scheduler
    process_signals
    Qt6::Core
    Qt6::Gui
)

add_dependencies(process_scheduler_benchmark image_worker)


# ---- Module 1: Process Engine GUI ----

target_sources(parallel_image_processor PRIVATE
    module1-242802/src/gui/process_panel.cpp
    module1-242802/src/gui/process_panel.h
)

target_link_libraries(parallel_image_processor PRIVATE
    process_scheduler
    process_signals
)

add_dependencies(parallel_image_processor image_worker)


# ---- Module 3: Reusable Buffer Allocator ----

add_library(buffer_allocator STATIC
    module3-242679/src/modules/batch/buffer_allocator.cpp
    module3-242679/src/modules/batch/buffer_allocator.h
)

target_include_directories(buffer_allocator PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(buffer_allocator PUBLIC
    Threads::Threads
)

if(BUILD_TESTING)

    add_executable(buffer_allocator_tests
        module3-242679/tests/buffer_allocator_tests.cpp
    )

    target_link_libraries(buffer_allocator_tests PRIVATE
        buffer_allocator
        Threads::Threads
    )

    add_test(
        NAME buffer_allocator_tests
        COMMAND buffer_allocator_tests
    )

    set_tests_properties(
        buffer_allocator_tests
        PROPERTIES TIMEOUT 15
    )

endif()


# ---- Module 3: Batch Image Pipeline ----

add_library(batch_pipeline STATIC
    module3-242679/src/modules/batch/batch_pipeline.cpp
    module3-242679/src/modules/batch/batch_pipeline.h
)

target_include_directories(batch_pipeline PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(batch_pipeline PUBLIC
    buffer_allocator
    image_processing
    g9_common
    Qt6::Core
    Qt6::Gui
    Threads::Threads
)

if(BUILD_TESTING)

    add_executable(batch_pipeline_tests
        module3-242679/tests/batch_pipeline_tests.cpp
    )

    target_link_libraries(batch_pipeline_tests PRIVATE
        batch_pipeline
    )

    add_test(
        NAME batch_pipeline_tests
        COMMAND batch_pipeline_tests
    )

    set_tests_properties(
        batch_pipeline_tests
        PROPERTIES TIMEOUT 60
    )

endif()


# ---- Module 3: Batch Verification IPC ----

add_executable(batch_worker
    module3-242679/src/modules/batch/batch_worker_main.cpp
)

target_link_libraries(batch_worker PRIVATE
    Qt6::Core
    Qt6::Gui
)

add_library(batch_ipc_runner STATIC
    module3-242679/src/modules/batch/batch_ipc_runner.cpp
    module3-242679/src/modules/batch/batch_ipc_runner.h
)

target_include_directories(batch_ipc_runner PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(batch_ipc_runner PUBLIC
    Qt6::Core
    Threads::Threads
)

if(BUILD_TESTING)

    add_executable(batch_ipc_tests
        module3-242679/tests/batch_ipc_tests.cpp
    )

    target_link_libraries(batch_ipc_tests PRIVATE
        batch_ipc_runner
        Qt6::Core
        Qt6::Gui
    )

    add_dependencies(batch_ipc_tests batch_worker)

    add_test(
        NAME batch_ipc_tests
        COMMAND batch_ipc_tests
    )

    set_tests_properties(
        batch_ipc_tests
        PROPERTIES TIMEOUT 30
    )

endif()


# ---- Module 3: Batch Signal Handling ----

add_library(batch_signals STATIC
    module3-242679/src/modules/batch/batch_signals.cpp
    module3-242679/src/modules/batch/batch_signals.h
)

target_include_directories(batch_signals PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(batch_signals PUBLIC
    Threads::Threads
)

if(BUILD_TESTING)

    add_executable(batch_signal_tests
        module3-242679/tests/batch_signal_tests.cpp
    )

    target_link_libraries(batch_signal_tests PRIVATE
        batch_signals
        Threads::Threads
    )

    add_test(
        NAME batch_signal_tests
        COMMAND batch_signal_tests
    )

    set_tests_properties(
        batch_signal_tests
        PROPERTIES TIMEOUT 15
    )

endif()


# ---- Module 3: Integrated IPC and Signals ----

target_link_libraries(batch_pipeline PUBLIC
    batch_ipc_runner
    batch_signals
)

add_dependencies(batch_pipeline batch_worker)


if(BUILD_TESTING)

    add_executable(batch_integration_tests
        module3-242679/tests/batch_integration_tests.cpp
    )

    target_link_libraries(batch_integration_tests PRIVATE
        batch_pipeline
        batch_signals
        batch_ipc_runner
    )

    add_dependencies(batch_integration_tests batch_worker)

    add_test(
        NAME batch_integration_tests
        COMMAND batch_integration_tests
    )

    set_tests_properties(
        batch_integration_tests
        PROPERTIES TIMEOUT 60
    )

endif()


# ---- Module 3: Buffer Allocation Benchmark ----

add_executable(buffer_allocator_benchmark
    module3-242679/benchmarks/buffer_allocator_benchmark.cpp
)

target_link_libraries(buffer_allocator_benchmark PRIVATE
    buffer_allocator
    Threads::Threads
)


# ---- Module 3: Batch Pipeline GUI ----

target_sources(parallel_image_processor PRIVATE
    module3-242679/src/gui/batch_panel.cpp
    module3-242679/src/gui/batch_panel.h
)

target_link_libraries(parallel_image_processor PRIVATE
    batch_pipeline
    batch_ipc_runner
    batch_signals
)

add_dependencies(parallel_image_processor batch_worker)


# ---- Group Integration: FIFO Communication ----

add_library(group_fifo STATIC
    app/src/modules/integration/fifo_channel.cpp
    app/src/modules/integration/fifo_channel.h
)

target_include_directories(group_fifo PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(group_fifo PUBLIC
    g9_common
    Qt6::Core
    Threads::Threads
)


# ---- Group Integration: Three-FIFO Ring ----

target_sources(group_fifo PRIVATE
    app/src/modules/integration/fifo_ring.cpp
    app/src/modules/integration/fifo_ring.h
)

if(BUILD_TESTING)

    add_executable(group_fifo_tests
        tests/group_fifo_tests.cpp
    )

    target_link_libraries(group_fifo_tests PRIVATE
        group_fifo
        Qt6::Core
        Threads::Threads
    )

    add_test(
        NAME group_fifo_tests
        COMMAND group_fifo_tests
    )

    set_tests_properties(
        group_fifo_tests
        PROPERTIES TIMEOUT 15
    )

endif()

# ---- Group Integration: Actual Image Pipeline ----

add_library(integrated_pipeline STATIC
    app/src/modules/integration/integrated_pipeline.cpp
    app/src/modules/integration/integrated_pipeline.h
)

target_include_directories(integrated_pipeline PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(integrated_pipeline PUBLIC
    group_fifo
    process_scheduler
    thread_pool_image_runner
    batch_pipeline
    Qt6::Core
    Qt6::Gui
    Threads::Threads
)

add_dependencies(integrated_pipeline
    image_worker
    batch_worker
)


# ---- Group Integration: End-to-End Tests ----

if(BUILD_TESTING)

    add_executable(integrated_pipeline_tests
        tests/integrated_pipeline_tests.cpp
    )

    target_link_libraries(integrated_pipeline_tests PRIVATE
        integrated_pipeline
        process_signals
        Qt6::Core
        Qt6::Gui
    )

    add_dependencies(integrated_pipeline_tests
        image_worker
        batch_worker
    )

    add_test(
        NAME integrated_pipeline_tests
        COMMAND integrated_pipeline_tests
    )

    set_tests_properties(
        integrated_pipeline_tests
        PROPERTIES TIMEOUT 60
    )

endif()

# ---- Group Integration: Demonstration Program ----

add_executable(integrated_demo
    demos/integrated_demo.cpp
)

target_link_libraries(integrated_demo PRIVATE
    integrated_pipeline
    process_signals
    Qt6::Core
    Qt6::Gui
)

add_dependencies(integrated_demo
    image_worker
    batch_worker
)


# ---- Group Integration: Cancellation Tests ----

if(BUILD_TESTING)

    add_executable(integrated_cancellation_tests
        tests/integrated_cancellation_tests.cpp
    )

    target_link_libraries(
        integrated_cancellation_tests PRIVATE
        integrated_pipeline
        process_signals
        Qt6::Core
        Qt6::Gui
        Threads::Threads
    )

    add_dependencies(
        integrated_cancellation_tests
        image_worker
        batch_worker
    )

    add_test(
        NAME integrated_cancellation_tests
        COMMAND integrated_cancellation_tests
    )

    set_tests_properties(
        integrated_cancellation_tests
        PROPERTIES TIMEOUT 180
    )

endif()


# ---- Group Integration: GUI Panel ----

target_sources(parallel_image_processor PRIVATE
    app/src/gui/integrated_panel.cpp
    app/src/gui/integrated_panel.h
)

target_link_libraries(parallel_image_processor PRIVATE
    integrated_pipeline
)

add_dependencies(parallel_image_processor
    image_worker
    batch_worker
)

# ---- Group Process Control ----

add_library(group_process_control STATIC
    extra-feature/src/modules/group_control/process_group.cpp
    extra-feature/src/modules/group_control/process_group.h
)

target_include_directories(group_process_control PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extra-feature/src
)

target_link_libraries(group_process_control PUBLIC
    Threads::Threads
)


if(BUILD_TESTING)

    add_executable(process_group_tests
        extra-feature/tests/process_group_tests.cpp
    )

    target_link_libraries(process_group_tests PRIVATE
        group_process_control
        Threads::Threads
    )

    add_test(
        NAME process_group_tests
        COMMAND process_group_tests
    )

    set_tests_properties(
        process_group_tests
        PROPERTIES TIMEOUT 20
    )

endif()


if(BUILD_TESTING)

    add_executable(group_image_worker_tests
        extra-feature/tests/group_image_worker_tests.cpp
    )

    target_link_libraries(group_image_worker_tests PRIVATE
        group_process_control
        process_scheduler
        process_signals
        Qt6::Core
        Qt6::Gui
        Threads::Threads
    )

    add_dependencies(group_image_worker_tests
        image_worker
    )

    add_test(
        NAME group_image_worker_tests
        COMMAND group_image_worker_tests
    )

    set_tests_properties(
        group_image_worker_tests
        PROPERTIES TIMEOUT 90
    )

endif()


target_sources(group_process_control PRIVATE
    extra-feature/src/modules/group_control/execution_control.cpp
    extra-feature/src/modules/group_control/execution_control.h
)


if(BUILD_TESTING)

    add_executable(execution_control_tests
        extra-feature/tests/execution_control_tests.cpp
    )

    target_link_libraries(execution_control_tests PRIVATE
        group_process_control
        Threads::Threads
    )

    add_test(
        NAME execution_control_tests
        COMMAND execution_control_tests
    )

    set_tests_properties(
        execution_control_tests
        PROPERTIES TIMEOUT 15
    )

endif()


# ---- Shared Execution Control: Thread Pool ----

target_link_libraries(thread_pool_engine PUBLIC
    group_process_control
)


# ---- Shared Execution Control: Process Scheduler ----

target_link_libraries(process_scheduler PUBLIC
    group_process_control
)


# ---- Shared Execution Control: Batch Pipeline ----

target_link_libraries(batch_pipeline PUBLIC
    group_process_control
)


# ---- Synchronized Process Worker Registration ----

target_link_libraries(process_engine PUBLIC
    group_process_control
)


# ---- Central Integrated Group Control ----

target_link_libraries(integrated_pipeline PUBLIC
    group_process_control
)


# ---- Integrated Group Control Tests ----

if(BUILD_TESTING)

    add_executable(integrated_group_tests
        extra-feature/tests/integrated_group_tests.cpp
    )

    target_link_libraries(integrated_group_tests PRIVATE
        integrated_pipeline
        process_signals
        Qt6::Core
        Qt6::Gui
        Threads::Threads
    )

    add_dependencies(integrated_group_tests
        image_worker
        batch_worker
    )

    add_test(
        NAME integrated_group_tests
        COMMAND integrated_group_tests
    )

    set_tests_properties(
        integrated_group_tests
        PROPERTIES TIMEOUT 180
    )

endif()


# ---- Group Control Performance Benchmark ----

add_executable(group_control_benchmark
    extra-feature/benchmarks/group_control_benchmark.cpp
)

target_link_libraries(group_control_benchmark PRIVATE
    group_process_control
    process_scheduler
    process_signals
    Qt6::Core
    Qt6::Gui
    Threads::Threads
)

add_dependencies(group_control_benchmark
    image_worker
)


# GUI header paths for the reorganized repository
target_include_directories(parallel_image_processor PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/app/src/gui
    ${CMAKE_CURRENT_SOURCE_DIR}/module1-242802/src/gui
    ${CMAKE_CURRENT_SOURCE_DIR}/module2-242760/src/gui
    ${CMAKE_CURRENT_SOURCE_DIR}/module3-242679/src/gui
)
