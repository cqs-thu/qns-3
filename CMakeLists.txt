# The quantum module keeps the state of all qubits as a tensor network, which
# it contracts with the ExaTN library (https://github.com/ORNL-QCI/exatn).
# ExaTN is not part of ns-3. Tell CMake where it is installed with
#
#   ./ns3 configure -- -DExaTN_DIR=/path/to/exatn
#
# or with the environment variable ExaTN_DIR. The default is ~/.exatn, the
# install prefix that ExaTN itself uses by default. Without ExaTN the module
# is skipped and the rest of ns-3 builds as usual.
if(NOT ExaTN_DIR)
  if(DEFINED ENV{ExaTN_DIR})
    set(ExaTN_DIR "$ENV{ExaTN_DIR}")
  else()
    set(ExaTN_DIR "$ENV{HOME}/.exatn")
  endif()
endif()
set(quantum_exatn_dir "${ExaTN_DIR}")

# The package file of ExaTN appends compiler flags to CMAKE_CXX_FLAGS. Keep
# them out of the module, where they would disable the precompiled headers,
# and give them to the one source file that includes ExaTN headers.
set(quantum_cxx_flags "${CMAKE_CXX_FLAGS}")
find_package(ExaTN QUIET)
string(REPLACE "${quantum_cxx_flags}" "" quantum_exatn_flags "${CMAKE_CXX_FLAGS}")
separate_arguments(quantum_exatn_flags)
set(CMAKE_CXX_FLAGS "${quantum_cxx_flags}")
if(NOT ExaTN_FOUND)
  message(
    ${HIGHLIGHTED_STATUS}
    "Skipping contrib/quantum: ExaTN was not found in ${quantum_exatn_dir}; see contrib/quantum/README.md"
  )
  return()
endif()

include_directories(SYSTEM ${EXATN_INCLUDE_DIRS} ${EXATN_INCLUDE_ROOT})

# Optional: cuTensorNet, a library of NVIDIA cuQuantum, for the backend
# ns3::CuTensorNetBackend, which contracts tensor networks on a GPU. Tell CMake
# where cuQuantum is installed with
#
#   ./ns3 configure -- -DCUTENSORNET_ROOT=/path/to/cuquantum
#
# or with the environment variable CUTENSORNET_ROOT. cuTENSOR is looked for in
# the same directory unless CUTENSOR_ROOT names another one, and the CUDA
# toolkit where CMake finds it (CUDAToolkit_ROOT). Without cuTensorNet the
# module builds as usual, and the backend stops with a message if it is chosen.
set(quantum_gpu_libraries)
foreach(root CUTENSORNET_ROOT CUTENSOR_ROOT)
  if(NOT ${root} AND DEFINED ENV{${root}})
    set(${root} "$ENV{${root}}")
  endif()
endforeach()
if(CUTENSORNET_ROOT)
  if(NOT CUTENSOR_ROOT)
    set(CUTENSOR_ROOT "${CUTENSORNET_ROOT}")
  endif()
  find_package(CUDAToolkit QUIET)
  find_path(
    quantum_cutensornet_include cutensornet.h
    HINTS "${CUTENSORNET_ROOT}/include"
    NO_DEFAULT_PATH
  )
  find_library(
    quantum_cutensornet_library cutensornet
    HINTS "${CUTENSORNET_ROOT}/lib" "${CUTENSORNET_ROOT}/lib64"
    NO_DEFAULT_PATH
  )
  find_library(
    quantum_cutensor_library cutensor
    HINTS "${CUTENSOR_ROOT}/lib/${CUDAToolkit_VERSION_MAJOR}" "${CUTENSOR_ROOT}/lib"
          "${CUTENSOR_ROOT}/lib64"
    NO_DEFAULT_PATH
  )
  if(CUDAToolkit_FOUND
     AND quantum_cutensornet_include
     AND quantum_cutensornet_library
     AND quantum_cutensor_library
  )
    message(STATUS "contrib/quantum: cuTensorNet found in ${CUTENSORNET_ROOT}")
    # cuTensorNet loads cuTENSOR by name, so the module must name it as well.
    set(quantum_gpu_libraries
        "${quantum_cutensornet_library}" -Wl,--no-as-needed "${quantum_cutensor_library}"
        -Wl,--as-needed CUDA::cudart
    )
    set(quantum_gpu_options "-isystem${quantum_cutensornet_include}")
    foreach(directory ${CUDAToolkit_INCLUDE_DIRS})
      list(APPEND quantum_gpu_options "-isystem${directory}")
    endforeach()
    set_source_files_properties(
      model/cu-tensor-net-backend.cc
      PROPERTIES COMPILE_DEFINITIONS QUANTUM_HAVE_CUTENSORNET
                 COMPILE_OPTIONS "${quantum_gpu_options}"
                 SKIP_PRECOMPILE_HEADERS ON
    )
  else()
    message(
      ${HIGHLIGHTED_STATUS}
      "contrib/quantum: cuTensorNet, cuTENSOR or the CUDA toolkit was not found (CUTENSORNET_ROOT is ${CUTENSORNET_ROOT}); ns3::CuTensorNetBackend is disabled"
    )
  endif()
endif()
set_source_files_properties(
  model/tensor-network-backend.cc
  PROPERTIES COMPILE_OPTIONS "${quantum_exatn_flags}"
             SKIP_PRECOMPILE_HEADERS ON
)

# The tests that run an example program need the examples.
set(example_as_test_suite)
if(${ENABLE_EXAMPLES})
  set(example_as_test_suite
      test/quantum-refusal-test-suite.cc
  )
endif()

build_lib(
  LIBNAME quantum
  SOURCE_FILES helper/distillation-helper.cc
               helper/distillation-nested-adapted-helper.cc
               helper/distillation-nested-helper.cc
               helper/entanglement-swap-adapted-helper.cc
               helper/entanglement-swap-adapted-local-helper.cc
               helper/entanglement-swap-helper.cc
               helper/quantum-application-helper.cc
               helper/quantum-channel-helper.cc
               helper/quantum-net-stack-helper.cc
               helper/teleportation-adapted-helper.cc
               helper/teleportation-chain-adapted-helper.cc
               helper/teleportation-helper.cc
               model/cu-tensor-net-backend.cc
               model/distillation-destination-application.cc
               model/distillation-nested-adapted-application.cc
               model/distillation-nested-destination-application.cc
               model/distillation-nested-source-application.cc
               model/distillation-source-application.cc
               model/distribute-epr-protocol.cc
               model/entanglement-swap-adapted-application.cc
               model/entanglement-swap-adapted-local-application.cc
               model/entanglement-swap-destination-application.cc
               model/entanglement-swap-source-application.cc
               model/quantum-application.cc
               model/quantum-backend.cc
               model/quantum-basis.cc
               model/quantum-channel.cc
               model/quantum-error-model.cc
               model/quantum-memory.cc
               model/quantum-net-device.cc
               model/quantum-node.cc
               model/quantum-operation.cc
               model/quantum-phy-entity.cc
               model/quantum-protocol-header.cc
               model/qubit.cc
               model/stabilizer-backend.cc
               model/teleportation-adapted-application.cc
               model/teleportation-chain-adapted-application.cc
               model/teleportation-destination-application.cc
               model/teleportation-source-application.cc
               model/tensor-network-backend.cc
  HEADER_FILES helper/distillation-helper.h
               helper/distillation-nested-adapted-helper.h
               helper/distillation-nested-helper.h
               helper/entanglement-swap-adapted-helper.h
               helper/entanglement-swap-adapted-local-helper.h
               helper/entanglement-swap-helper.h
               helper/quantum-application-helper.h
               helper/quantum-channel-helper.h
               helper/quantum-net-stack-helper.h
               helper/teleportation-adapted-helper.h
               helper/teleportation-chain-adapted-helper.h
               helper/teleportation-helper.h
               model/cu-tensor-net-backend.h
               model/distillation-destination-application.h
               model/distillation-nested-adapted-application.h
               model/distillation-nested-destination-application.h
               model/distillation-nested-source-application.h
               model/distillation-source-application.h
               model/distribute-epr-protocol.h
               model/entanglement-swap-adapted-application.h
               model/entanglement-swap-adapted-local-application.h
               model/entanglement-swap-destination-application.h
               model/entanglement-swap-source-application.h
               model/quantum-application.h
               model/quantum-backend.h
               model/quantum-basis.h
               model/quantum-channel.h
               model/quantum-error-model.h
               model/quantum-memory.h
               model/quantum-net-device.h
               model/quantum-node.h
               model/quantum-operation.h
               model/quantum-phy-entity.h
               model/quantum-protocol-header.h
               model/qubit.h
               model/stabilizer-backend.h
               model/teleportation-adapted-application.h
               model/teleportation-chain-adapted-application.h
               model/teleportation-destination-application.h
               model/teleportation-source-application.h
               model/tensor-network-backend.h
  LIBRARIES_TO_LINK ${libinternet}
                    exatn::exatn
                    ${quantum_gpu_libraries}
  TEST_SOURCES test/quantum-test-suite.cc
               ${example_as_test_suite}
)
