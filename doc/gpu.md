# Running on a GPU

qns-3 can contract its tensor networks on an NVIDIA GPU in two ways:

1. with the backend `ns3::CuTensorNetBackend`, which uses cuTensorNet of
   NVIDIA cuQuantum. This is the simpler way: cuQuantum is installed from a
   package, and a simulation chooses the backend when it runs.
2. with `ns3::TensorNetworkBackend` and a build of ExaTN for the GPU, which
   needs the two patches in `patches/`.

Both give the same results as the CPU. Read "What to expect" in each part
first: for the protocols of this module a GPU does not make a contraction
faster, because the tensors are small.

## 1. The cuTensorNet backend

### Requirements

- An NVIDIA GPU and the CUDA toolkit. Tested with an RTX 4090 and CUDA 12.6.
- cuQuantum with cuTensorNet, and cuTENSOR. Tested with cuQuantum 24.11
  (cuTensorNet 2.6.0) and cuTENSOR 2.0.2. NVIDIA distributes both as conda and
  pip packages and as archives.

### Build

Tell CMake where cuQuantum is. ExaTN is still needed for the module as a
whole.

```bash
./ns3 configure --enable-examples --enable-tests -- \
      -DCUTENSORNET_ROOT=/path/to/cuquantum \
      -DCUTENSOR_ROOT=/path/to/cutensor \
      -DCUDAToolkit_ROOT=/usr/local/cuda
./ns3 build
```

`CUTENSOR_ROOT` is only needed when cuTENSOR is not in the directory of
cuQuantum, and `CUDAToolkit_ROOT` only when CMake does not find CUDA by
itself. The configuration prints `contrib/quantum: cuTensorNet found in ...`.
Without these options the module builds as before, and choosing the backend
stops the simulation with a message.

### Run

```bash
export CUDA_VISIBLE_DEVICES=0        # the GPU to use
./ns3 run "distillation-nested-adapted-example --nPairs=128 --ns3::QuantumPhyEntity::BackendType=ns3::CuTensorNetBackend"
./test.py -s quantum                 # also tests the backend when a GPU is visible
```

The backend uses the first GPU that the process sees and takes memory as it
needs it, a few tens of megabytes for the examples. On a shared machine set
`CUDA_VISIBLE_DEVICES` to a card that is free.

### What to expect

Measured on one RTX 4090 against the ExaTN backend on one CPU core of the same
server. The results are identical to the six digits that the examples print,
except where noted.

| Run | ExaTN, one core | cuTensorNet, one GPU |
| --- | --- | --- |
| `entanglement-swap-adapted-example --nNodes=64` | 0.3 s | 1.0 s |
| `teleportation-chain-adapted-example --nNodes=64` | 0.4 s | 1.1 s |
| `entanglement-swap-adapted-local-example --nNodes=1024` | 2.6 s | 3.5 s |
| `distillation-nested-adapted-example --nPairs=128` | 0.8 s | 1.6 s |
| `distillation-nested-adapted-example --nPairs=512` | 3.8 s | 5.4 s |
| `entanglement-swap-example --nNodes=16` (sampled) | 0.7 s | 1.2 s |
| `entanglement-swap-example --nNodes=64` (sampled) | 9.7 s | 1.2 s |
| `teleportation-chain-example --nNodes=16` (sampled) | 0.5 s | 1.4 s |
| `distillation-nested-example --nPairs=16` (sampled) | 0.5 s | 0.8 s |

Three things explain the numbers:

- Starting CUDA and cuTensorNet takes about 0.7 s, once per process. Short runs
  are therefore slower.
- One contraction on the GPU costs a fraction of a millisecond to a few
  milliseconds whatever its size, because the tensors are tiny. The GPU itself
  gains nothing here; it would with tensors of more than about twenty legs.
- The backend contracts only the block of the qubits that a query asks about
  and keeps a small block as one tensor. This is why the sampled chain of 64
  nodes, which measures 124 times, is faster than on the ExaTN backend, which
  contracts the network of all qubits at every measurement. The gain comes
  from the bookkeeping, not from the GPU.

The run with 512 pairs differs in the sixth digit (0.500003 and 0.500004):
the state is divided by a very small success probability, which amplifies
rounding.

## 2. ExaTN built for the GPU

The module itself needs no change: you build ExaTN with CUDA, with the two
patches in `patches/`, and build ns-3 against it.

### Requirements

- An NVIDIA GPU and the CUDA toolkit. Tested with an RTX 4090 and CUDA 12.6.
- ExaTN revision `c528f7e`, as for the CPU build.

### 1. Build ExaTN for the GPU

```bash
git clone --recursive https://github.com/ORNL-QCI/exatn.git exatn-gpu
git -C exatn-gpu apply /path/to/quantum/patches/exatn.patch
git -C exatn-gpu/tpls/ExaTensor apply /path/to/quantum/patches/exatensor.patch

export PATH=/usr/local/cuda/bin:$PATH    # the build calls nvcc
cmake -S exatn-gpu -B exatn-gpu/build -G "Unix Makefiles" \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=$HOME/.exatn-gpu \
      -DENABLE_CUDA=True \
      -DCUDA_TOOLKIT_ROOT_DIR=/usr/local/cuda \
      -DCUDA_HOST_COMPILER=/usr/bin/g++ \
      -DCUDA_ARCH_BIN=89 \
      -DBLAS_LIB=ATLAS -DBLAS_PATH=/usr/lib/x86_64-linux-gnu -DWITH_LAPACK=ON \
      -DEXATN_BUILD_TESTS=OFF \
      -DCMAKE_DISABLE_FIND_PACKAGE_MPI=ON \
      -DCMAKE_DISABLE_FIND_PACKAGE_Python=ON
cmake --build exatn-gpu/build -j 8
cmake --install exatn-gpu/build
```

Notes:

- `CUDA_ARCH_BIN` is the compute capability of the GPU without the dot: 89 for
  an RTX 4090, whose capability is 8.9.
- Install to a prefix of its own and keep the CPU build. A program linked with
  the GPU build aborts at start on a machine where it sees no GPU.
- The other options are those of the CPU build; see `README.md`.
- To rebuild after changing a patch, first remove the files that the build
  left in the source tree: `git -C exatn-gpu/tpls/ExaTensor clean -fdxq`.

#### The two patches

- `patches/exatn.patch` fixes a crash at exit. `exatn::initialize()` could
  return before ExaTN had started CUDA. A program that then registers
  `exatn::finalize()` to run at exit, as this module does, ended with
  `#FATAL(exatn::runtime::TalshNodeExecutor): Unable to shut down TAL-SH!`
  after printing its results.
- `patches/exatensor.patch` adds two environment variables, described below.
  Without it ExaTN sends only very large contractions to the GPU, and no
  setting changes that.

### 2. Build ns-3 against it

```bash
./ns3 configure --enable-examples --enable-tests -- -DExaTN_DIR=$HOME/.exatn-gpu
./ns3 build
```

### 3. Run

```bash
export OMP_NUM_THREADS=1
export CUDA_VISIBLE_DEVICES=0        # the GPU to use
export TALSH_GPU_BUFFER_MB=2048      # memory to reserve on it
export TALSH_GFLOP_THRESH_GPU=0      # send every contraction to the GPU
./ns3 run "distillation-nested-adapted-example --nPairs=128"
```

| Variable | Meaning | Without it |
| --- | --- | --- |
| `CUDA_VISIBLE_DEVICES` | The GPUs that ExaTN may use | ExaTN uses every GPU of the machine |
| `TALSH_GPU_BUFFER_MB` | Memory that ExaTN reserves on each GPU, in MiB. The largest tensor on a GPU can take one sixth of it | 90 % of the free memory of each GPU |
| `TALSH_GFLOP_THRESH_GPU` | A contraction goes to the GPU if it is larger than this many billion multiplications | 4, which no example of this module reaches |

On a shared machine, pick an idle GPU with `nvidia-smi` and always set the
first two variables. The module prints a reminder when `CUDA_VISIBLE_DEVICES`
is not set.

To check that the GPU did the work, look at the statistics that ExaTN prints
when the program ends:

```text
#MSG(TAL-SH::NV-TAL): Statistics on GPU #0:
 Number of tasks submitted: 2978
 Number of tasks completed: 2978
 Number of tasks failed   : 0
 Number of Flops processed: 1.21346E+06
#MSG(TAL-SH::CP-TAL): Statistics on CPU:
 Number of Flops processed    :      0.00000000000000D+00
```

### What to expect

Measured on one RTX 4090 against one CPU core of the same server, with every
contraction sent to the GPU. The results are identical in every case.

| Run | CPU | GPU | Contractions on the GPU |
| --- | --- | --- | --- |
| Test suite | 0.4 s | 2.2 s | 6375 |
| `entanglement-swap-adapted-example --nNodes=64` | 0.2 s | 1.7 s | 2027 |
| `teleportation-chain-adapted-example --nNodes=64` | 0.3 s | 1.9 s | 3545 |
| `entanglement-swap-adapted-local-example --nNodes=1024` | 2.3 s | 4.1 s | 41878 |
| `distillation-nested-adapted-example --nPairs=128` | 0.4 s | 2.1 s | 9073 |
| `distillation-nested-adapted-example --nPairs=512` | 2.4 s | 4.6 s | 36227 |
| `entanglement-swap-example --nNodes=16` | 0.3 s | 2.1 s | 10812 |

The GPU is slower here for two reasons. Starting CUDA takes about 1.5 s. And a
contraction of these networks is a few thousand multiplications, which costs
less to compute on the CPU than to hand to a GPU.

A GPU pays off when single contractions are large. The product of two complex
2048 x 2048 matrices, 7e10 multiplications, takes 0.14 s on the RTX 4090 and
36 s on one core with the reference BLAS (an optimized BLAS would narrow the
gap). A simulation reaches this size when single tensors have more than about
twenty qubit legs, far beyond the protocols of this module.

### Limits

- ExaTN supports NVIDIA GPUs only and has had no commits since 2023.
- All GPU work goes through TAL-SH, the library inside ExaTN. Its settings
  are those of the table above.
