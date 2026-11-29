build_lib_example(
  NAME teleportation-chain-example
  SOURCE_FILES teleportation-chain-example.cc
  LIBRARIES_TO_LINK ${libquantum}
                    ${libcsma}
)

build_lib_example(
  NAME teleportation-chain-adapted-example
  SOURCE_FILES teleportation-chain-adapted-example.cc
  LIBRARIES_TO_LINK ${libquantum}
                    ${libcsma}
)

build_lib_example(
  NAME entanglement-swap-example
  SOURCE_FILES entanglement-swap-example.cc
  LIBRARIES_TO_LINK ${libquantum}
                    ${libcsma}
)

build_lib_example(
  NAME entanglement-swap-adapted-example
  SOURCE_FILES entanglement-swap-adapted-example.cc
  LIBRARIES_TO_LINK ${libquantum}
                    ${libcsma}
)

build_lib_example(
  NAME entanglement-swap-adapted-local-example
  SOURCE_FILES entanglement-swap-adapted-local-example.cc
  LIBRARIES_TO_LINK ${libquantum}
                    ${libcsma}
)

build_lib_example(
  NAME distillation-nested-example
  SOURCE_FILES distillation-nested-example.cc
  LIBRARIES_TO_LINK ${libquantum}
                    ${libcsma}
)

build_lib_example(
  NAME distillation-nested-adapted-example
  SOURCE_FILES distillation-nested-adapted-example.cc
  LIBRARIES_TO_LINK ${libquantum}
                    ${libcsma}
)


build_lib_example(
  NAME quantum-refusal-example
  SOURCE_FILES quantum-refusal-example.cc
  LIBRARIES_TO_LINK ${libquantum}
)
