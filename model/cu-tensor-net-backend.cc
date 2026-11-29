/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "cu-tensor-net-backend.h"

#include "quantum-operation.h"

#include "ns3/abort.h"
#include "ns3/assert.h"
#include "ns3/log.h"
#include "ns3/uinteger.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <queue>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#ifdef QUANTUM_HAVE_CUTENSORNET
#include <cuda_runtime.h>
#include <cutensornet.h>
#endif

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("CuTensorNetBackend");

NS_OBJECT_ENSURE_REGISTERED(CuTensorNetBackend);

namespace
{

/// Label of a mode: of one open leg, or of two legs that are joined.
using Mode = int32_t;

/// A tensor of the network.
struct Tensor
{
    std::vector<Mode> modes;                       //!< Modes of the legs; the first varies fastest
    std::vector<int64_t> extents;                  //!< Extents of the legs
    std::shared_ptr<const QuantumTensorData> data; //!< Entries
    bool conjugate{false};                         //!< Whether to take the complex conjugate
};

/// One step of a contraction: the positions of two tensors in the list of
/// tensors that are left. The two are removed and their product is appended.
/// This is the convention of numpy.einsum_path, which cuTensorNet uses.
using Step = std::pair<int32_t, int32_t>;

/**
 * Choose the order of a contraction with a greedy search: among the pairs of
 * tensors that share a mode, contract first the pair whose product is
 * smallest compared with the two.
 *
 * @param tensors The tensors.
 * @return The steps of the contraction.
 */
[[maybe_unused]] std::vector<Step>
MakePath(const std::vector<const Tensor*>& tensors)
{
    /// A tensor of the contraction: an input, or a product.
    struct Node
    {
        std::vector<Mode> modes; //!< Its modes, sorted
        double size{1};          //!< Number of entries
        bool alive{true};        //!< Whether it has not been contracted yet
    };

    static constexpr int32_t NONE = -1;
    std::vector<Node> nodes;
    std::unordered_map<Mode, double> extent;
    std::unordered_map<Mode, std::array<int32_t, 2>> holders;
    nodes.reserve(2 * tensors.size());
    for (const Tensor* tensor : tensors)
    {
        const auto id = static_cast<int32_t>(nodes.size());
        Node node;
        node.modes = tensor->modes;
        std::sort(node.modes.begin(), node.modes.end());
        for (std::size_t i = 0; i < tensor->modes.size(); ++i)
        {
            const Mode mode = tensor->modes[i];
            extent[mode] = static_cast<double>(tensor->extents[i]);
            node.size *= extent[mode];
            auto [it, isNew] = holders.try_emplace(mode, std::array<int32_t, 2>{id, NONE});
            if (!isNew)
            {
                it->second[1] = id;
            }
        }
        nodes.push_back(std::move(node));
    }

    // The size of the product of two tensors, and what the pair is rated by.
    auto product = [&](int32_t a, int32_t b) {
        double shared = 1;
        std::vector<Mode> common;
        std::set_intersection(nodes[a].modes.begin(),
                              nodes[a].modes.end(),
                              nodes[b].modes.begin(),
                              nodes[b].modes.end(),
                              std::back_inserter(common));
        for (const Mode mode : common)
        {
            shared *= extent.at(mode);
        }
        return std::min(nodes[a].size * nodes[b].size / (shared * shared), 1e300);
    };
    using Candidate = std::tuple<double, int32_t, int32_t>;
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<>> candidates;
    auto propose = [&](int32_t a, int32_t b) {
        candidates.emplace(product(a, b) - nodes[a].size - nodes[b].size, a, b);
    };
    for (const auto& [mode, pair] : holders)
    {
        if (pair[1] != NONE)
        {
            propose(pair[0], pair[1]);
        }
    }

    // The list of the tensors that are left, as cuTensorNet numbers them.
    std::vector<int32_t> left(nodes.size());
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        left[i] = static_cast<int32_t>(i);
    }
    std::vector<Step> path;
    auto contract = [&](int32_t a, int32_t b) {
        const auto posA = std::find(left.begin(), left.end(), a) - left.begin();
        const auto posB = std::find(left.begin(), left.end(), b) - left.begin();
        path.emplace_back(static_cast<int32_t>(posA), static_cast<int32_t>(posB));
        left.erase(left.begin() + std::max(posA, posB));
        left.erase(left.begin() + std::min(posA, posB));

        const auto id = static_cast<int32_t>(nodes.size());
        Node node;
        std::set_symmetric_difference(nodes[a].modes.begin(),
                                      nodes[a].modes.end(),
                                      nodes[b].modes.begin(),
                                      nodes[b].modes.end(),
                                      std::back_inserter(node.modes));
        node.size = product(a, b);
        nodes[a].alive = false;
        nodes[b].alive = false;
        nodes.push_back(std::move(node));
        left.push_back(id);
        for (const Mode mode : nodes[id].modes)
        {
            auto& pair = holders.at(mode);
            for (auto& holder : pair)
            {
                if (holder == a || holder == b)
                {
                    holder = id;
                }
            }
            const int32_t other = pair[0] == id ? pair[1] : pair[0];
            if (other != NONE)
            {
                propose(id, other);
            }
        }
        return id;
    };

    while (!candidates.empty())
    {
        const auto [score, a, b] = candidates.top();
        candidates.pop();
        if (nodes[a].alive && nodes[b].alive)
        {
            contract(a, b);
        }
    }
    // The tensors that are left share no mode: multiply them, smallest first.
    while (left.size() > 1)
    {
        std::sort(left.begin(), left.end(), [&](int32_t a, int32_t b) {
            return nodes[a].size < nodes[b].size;
        });
        contract(left[0], left[1]);
    }
    return path;
}

#ifdef QUANTUM_HAVE_CUTENSORNET

/**
 * Abort unless a call of cuTensorNet succeeded.
 *
 * @param status What the call returned.
 * @param what Name of the call.
 */
void
Check(cutensornetStatus_t status, const char* what)
{
    NS_ABORT_MSG_IF(status != CUTENSORNET_STATUS_SUCCESS,
                    "cuTensorNet failed in " << what << ": " << cutensornetGetErrorString(status));
}

/**
 * Abort unless a call of CUDA succeeded.
 *
 * @param status What the call returned.
 * @param what Name of the call.
 */
void
Check(cudaError_t status, const char* what)
{
    NS_ABORT_MSG_IF(status != cudaSuccess,
                    "CUDA failed in " << what << ": " << cudaGetErrorString(status));
}

/// A buffer in the memory of the GPU that grows when more is asked for.
class DeviceBuffer
{
  public:
    /**
     * Get the buffer.
     *
     * @param bytes Size that is needed.
     * @return The buffer, of at least that size; its old content is lost.
     */
    char* Get(std::size_t bytes)
    {
        if (bytes > m_size || !m_data)
        {
            Check(cudaFree(m_data), "cudaFree");
            m_size = std::max({bytes, 2 * m_size, MINIMUM});
            Check(cudaMalloc(&m_data, m_size), "cudaMalloc");
        }
        return static_cast<char*>(m_data);
    }

  private:
    static constexpr std::size_t MINIMUM{4096}; //!< Smallest size to allocate

    void* m_data{nullptr}; //!< The memory
    std::size_t m_size{0}; //!< Its size in bytes
};

/**
 * The GPU, as cuTensorNet sees it: one per process.
 *
 * The object is never destroyed. At the exit of a process the CUDA runtime
 * may be gone before static objects are, and it frees its memory itself.
 */
class Gpu
{
  public:
    /**
     * Get the GPU. The first call starts CUDA and cuTensorNet.
     * @return The GPU.
     */
    static Gpu& Get()
    {
        static Gpu* gpu = new Gpu;
        return *gpu;
    }

    /**
     * Contract a tensor network.
     *
     * @param tensors The tensors.
     * @param output The modes of the result, the first varying fastest.
     * @return The entries of the result.
     */
    QuantumTensorData Contract(const std::vector<const Tensor*>& tensors,
                               const std::vector<Mode>& output)
    {
        using Entry = QuantumTensorData::value_type;
        const auto nTensors = static_cast<int32_t>(tensors.size());

        // Copy the entries to the GPU in one piece. Tensors that share their
        // entries, such as a gate and its conjugate, share them there as well.
        std::unordered_map<const QuantumTensorData*, std::size_t> offsets;
        std::size_t bytes = 0;
        for (const Tensor* tensor : tensors)
        {
            if (offsets.emplace(tensor->data.get(), bytes).second)
            {
                const std::size_t size = tensor->data->size() * sizeof(Entry);
                bytes += (size + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT;
            }
        }
        m_staging.resize(bytes);
        for (const auto& [data, offset] : offsets)
        {
            std::memcpy(m_staging.data() + offset, data->data(), data->size() * sizeof(Entry));
        }
        char* input = m_input.Get(bytes);
        Check(cudaMemcpy(input, m_staging.data(), bytes, cudaMemcpyHostToDevice), "cudaMemcpy");

        std::vector<int32_t> nModes;
        std::vector<const int64_t*> extents;
        std::vector<const Mode*> modes;
        std::vector<cutensornetTensorQualifiers_t> qualifiers;
        std::vector<const void*> entries;
        std::unordered_map<Mode, int64_t> extent;
        for (const Tensor* tensor : tensors)
        {
            nModes.push_back(static_cast<int32_t>(tensor->modes.size()));
            extents.push_back(tensor->extents.data());
            modes.push_back(tensor->modes.data());
            qualifiers.push_back({tensor->conjugate ? 1 : 0, 0, 0});
            entries.push_back(input + offsets.at(tensor->data.get()));
            for (std::size_t i = 0; i < tensor->modes.size(); ++i)
            {
                extent[tensor->modes[i]] = tensor->extents[i];
            }
        }
        std::vector<int64_t> outputExtents;
        std::size_t outputSize = 1;
        for (const Mode mode : output)
        {
            outputExtents.push_back(extent.at(mode));
            outputSize *= static_cast<std::size_t>(extent.at(mode));
        }

        cutensornetNetworkDescriptor_t network;
        Check(cutensornetCreateNetworkDescriptor(m_handle,
                                                 nTensors,
                                                 nModes.data(),
                                                 extents.data(),
                                                 nullptr,
                                                 modes.data(),
                                                 qualifiers.data(),
                                                 static_cast<int32_t>(output.size()),
                                                 outputExtents.data(),
                                                 nullptr,
                                                 output.data(),
                                                 CUDA_C_64F,
                                                 CUTENSORNET_COMPUTE_64F,
                                                 &network),
              "cutensornetCreateNetworkDescriptor");

        // The order of the contraction is ours. The search of cuTensorNet is
        // made for large networks and takes longer than a small contraction.
        cutensornetContractionOptimizerInfo_t info;
        Check(cutensornetCreateContractionOptimizerInfo(m_handle, network, &info),
              "cutensornetCreateContractionOptimizerInfo");
        std::vector<cutensornetNodePair_t> pairs;
        for (const auto& [first, second] : MakePath(tensors))
        {
            pairs.push_back({first, second});
        }
        cutensornetContractionPath_t path{static_cast<int32_t>(pairs.size()), pairs.data()};
        Check(cutensornetContractionOptimizerInfoSetAttribute(
                  m_handle,
                  info,
                  CUTENSORNET_CONTRACTION_OPTIMIZER_INFO_PATH,
                  &path,
                  sizeof(path)),
              "cutensornetContractionOptimizerInfoSetAttribute");

        cutensornetWorkspaceDescriptor_t workspace;
        Check(cutensornetCreateWorkspaceDescriptor(m_handle, &workspace),
              "cutensornetCreateWorkspaceDescriptor");
        Check(cutensornetWorkspaceComputeContractionSizes(m_handle, network, info, workspace),
              "cutensornetWorkspaceComputeContractionSizes");
        int64_t scratchSize = 0;
        Check(cutensornetWorkspaceGetMemorySize(m_handle,
                                                workspace,
                                                CUTENSORNET_WORKSIZE_PREF_MIN,
                                                CUTENSORNET_MEMSPACE_DEVICE,
                                                CUTENSORNET_WORKSPACE_SCRATCH,
                                                &scratchSize),
              "cutensornetWorkspaceGetMemorySize");
        Check(cutensornetWorkspaceSetMemory(m_handle,
                                            workspace,
                                            CUTENSORNET_MEMSPACE_DEVICE,
                                            CUTENSORNET_WORKSPACE_SCRATCH,
                                            m_scratch.Get(static_cast<std::size_t>(scratchSize)),
                                            scratchSize),
              "cutensornetWorkspaceSetMemory");

        cutensornetContractionPlan_t plan;
        Check(cutensornetCreateContractionPlan(m_handle, network, info, workspace, &plan),
              "cutensornetCreateContractionPlan");
        char* result = m_output.Get(outputSize * sizeof(Entry));
        Check(cutensornetContractSlices(m_handle,
                                        plan,
                                        entries.data(),
                                        result,
                                        0,
                                        workspace,
                                        nullptr,
                                        nullptr),
              "cutensornetContractSlices");
        QuantumTensorData values(outputSize);
        Check(cudaMemcpy(values.data(), result, outputSize * sizeof(Entry), cudaMemcpyDeviceToHost),
              "cudaMemcpy");

        Check(cutensornetDestroyContractionPlan(plan), "cutensornetDestroyContractionPlan");
        Check(cutensornetDestroyWorkspaceDescriptor(workspace),
              "cutensornetDestroyWorkspaceDescriptor");
        Check(cutensornetDestroyContractionOptimizerInfo(info),
              "cutensornetDestroyContractionOptimizerInfo");
        Check(cutensornetDestroyNetworkDescriptor(network), "cutensornetDestroyNetworkDescriptor");
        return values;
    }

  private:
    Gpu()
    {
        Check(cutensornetCreate(&m_handle), "cutensornetCreate");
    }

    /// Alignment of the tensors in the memory of the GPU, which cuTensorNet recommends.
    static constexpr std::size_t ALIGNMENT{256};

    cutensornetHandle_t m_handle{nullptr}; //!< The library context
    std::vector<char> m_staging;           //!< Entries on their way to the GPU
    DeviceBuffer m_input;                  //!< Entries of the tensors of a contraction
    DeviceBuffer m_output;                 //!< Result of a contraction
    DeviceBuffer m_scratch;                //!< Working memory of a contraction
};

#endif /* QUANTUM_HAVE_CUTENSORNET */

/**
 * Wrap entries for a tensor.
 *
 * @param data The entries.
 * @return A shared copy.
 */
std::shared_ptr<const QuantumTensorData>
Share(const QuantumTensorData& data)
{
    return std::make_shared<const QuantumTensorData>(data);
}

} // namespace

/**
 * The tensor network of CuTensorNetBackend.
 *
 * Every valid qubit has two open legs, a ket leg and a bra leg. A gate adds
 * two tensors, the matrix on the ket legs and its conjugate on the bra legs;
 * noise adds two tensors that share one more mode, which runs over the Kraus
 * operators; a discarded qubit gets its two legs joined.
 */
class CuTensorNetBackend::Impl
{
  public:
    /// The two open modes of a qubit.
    struct Legs
    {
        Mode ket; //!< Mode of the ket leg
        Mode bra; //!< Mode of the bra leg
    };

    /// A group of qubits that may be entangled, and the tensors of their state.
    struct Block
    {
        std::vector<uint32_t> tensors;   //!< Ids of the tensors
        std::vector<std::string> qubits; //!< The valid qubits
    };

    /**
     * Create qubits whose state is one tensor.
     *
     * @param data Entries of the tensor, with the legs (bra_0 .. bra_{n-1},
     *             ket_0 .. ket_{n-1}): a density matrix row by row.
     * @param qubits Names of the qubits.
     */
    void GenerateMixed(std::shared_ptr<const QuantumTensorData> data,
                       const std::vector<std::string>& qubits);

    /**
     * Create qubits in a pure state as two tensors, the state vector and its
     * conjugate.
     *
     * @param data The state vector.
     * @param qubits Names of the qubits.
     */
    void GeneratePure(std::shared_ptr<const QuantumTensorData> data,
                      const std::vector<std::string>& qubits);

    /**
     * Apply a matrix to the ket legs of qubits and its conjugate to the bra legs.
     *
     * @param matrix Entries with the legs (in_0 .. in_{n-1}, out_0 .. out_{n-1}),
     *               and a last leg over the Kraus operators if there are any.
     * @param qubits Names of the qubits.
     * @param nKraus Number of Kraus operators; 0 for a gate.
     */
    void Apply(std::shared_ptr<const QuantumTensorData> matrix,
               const std::vector<std::string>& qubits,
               int64_t nKraus);

    /**
     * Get the matrix of a gate.
     *
     * @param gate Name of the gate.
     * @param data Matrix of the gate; it may be empty for a known gate.
     * @return The matrix.
     */
    std::shared_ptr<const QuantumTensorData> GetMatrix(const std::string& gate,
                                                       const QuantumTensorData& data);

    /**
     * Compute the reduced density matrix of some qubits.
     *
     * @param keep Names of the qubits.
     * @param zero If set, a qubit that is first projected onto |0> without
     *             renormalizing; it must not be among @p keep.
     * @param maxDense Largest block that is kept as one tensor.
     * @return The density matrix, row by row; a single number if @p keep is empty.
     */
    QuantumTensorData Reduce(const std::vector<std::string>& keep,
                             const std::string* zero,
                             uint32_t maxDense);

    /**
     * Discard a qubit: join its two legs.
     *
     * @param qubit Name of the qubit.
     */
    void Trace(const std::string& qubit);

    /**
     * Contract every block that is small enough into one tensor, and drop
     * the tensors that no valid qubit depends on.
     *
     * @param maxDense Largest block that is kept as one tensor.
     */
    void Compact(uint32_t maxDense);

    /**
     * Get the number of tensors.
     * @return The number of tensors.
     */
    std::size_t GetNTensors() const
    {
        return m_tensors.size();
    }

    /**
     * Get the number of contractions sent to the GPU.
     * @return The number of contractions.
     */
    uint64_t GetNContractions() const
    {
        return m_nContractions;
    }

  private:
    /// Stands for "no tensor" in the list of the tensors that hold a mode.
    static constexpr uint32_t NONE{UINT32_MAX};

    /**
     * Add a tensor to the network.
     *
     * @param tensor The tensor.
     * @return Its id.
     */
    uint32_t Add(Tensor tensor);

    /**
     * Remove a tensor from the network.
     *
     * @param id Id of the tensor.
     */
    void Remove(uint32_t id);

    /**
     * Find the block of some qubits: everything their state depends on.
     *
     * @param seeds Names of the qubits.
     * @return The block, or the union of the blocks.
     */
    Block FindBlock(const std::vector<std::string>& seeds) const;

    /**
     * Contract a block into one tensor with the legs (bra_0 .. bra_{v-1},
     * ket_0 .. ket_{v-1}) of its qubits, and put that tensor in its place.
     *
     * @param block The block.
     * @return The tensor.
     */
    const Tensor& Collapse(const Block& block);

    /**
     * Compute the reduced density matrix of some qubits of one block.
     *
     * @param block The block.
     * @param keep Names of the qubits, all in the block.
     * @param zero If set, a qubit of the block to project onto |0> first.
     * @param maxDense Largest block that is kept as one tensor.
     * @return The density matrix, row by row.
     */
    QuantumTensorData ReduceBlock(const Block& block,
                                  const std::vector<std::string>& keep,
                                  const std::string* zero,
                                  uint32_t maxDense);

    /**
     * Contract tensors on the GPU.
     *
     * @param tensors The tensors.
     * @param output The modes of the result, the first varying fastest.
     * @return The entries of the result.
     */
    QuantumTensorData Contract(const std::vector<const Tensor*>& tensors,
                               const std::vector<Mode>& output);

    /**
     * Drop the tensors that no valid qubit depends on.
     */
    void Sweep();

    /**
     * Allocate a label for a leg.
     *
     * @return A mode that no tensor uses or has used.
     */
    Mode NewMode();

    std::unordered_map<uint32_t, Tensor> m_tensors; //!< The tensors, by id
    /// The tensors that hold each mode: one for an open mode, two for a joined one.
    std::unordered_map<Mode, std::array<uint32_t, 2>> m_holders;
    std::unordered_map<std::string, Legs> m_legs;  //!< The open modes of each valid qubit
    std::unordered_map<Mode, std::string> m_owner; //!< The qubit of each open mode
    /// Matrices of the gates applied so far, by name.
    std::unordered_map<std::string, std::shared_ptr<const QuantumTensorData>> m_matrices;
    /// The identity, which joins the legs of a discarded qubit.
    std::shared_ptr<const QuantumTensorData> m_identity{Share(QuantumMatrix::IDENTITY)};
    /// The projector onto |0>.
    std::shared_ptr<const QuantumTensorData> m_projector{Share(QuantumMatrix::PROJECTOR_0)};
    Mode m_nextMode{0};          //!< The next unused mode
    uint32_t m_nextId{0};        //!< The next unused tensor id
    std::size_t m_sweepAt{256};  //!< Number of tensors at which unused ones are looked for
    uint64_t m_nContractions{0}; //!< Number of contractions sent to the GPU
};

Mode
CuTensorNetBackend::Impl::NewMode()
{
    // cuTensorNet labels the legs with 32-bit integers, and this backend
    // never uses a label twice.
    NS_ABORT_MSG_IF(m_nextMode == std::numeric_limits<Mode>::max(),
                    "CuTensorNetBackend has no labels left for the legs of its tensors: the "
                    "run applied about a billion gates and noise operations, which is more "
                    "than the backend supports");
    return m_nextMode++;
}

uint32_t
CuTensorNetBackend::Impl::Add(Tensor tensor)
{
    NS_ABORT_MSG_IF(m_nextId == NONE, "CuTensorNetBackend has no tensor ids left");
    const uint32_t id = m_nextId++;
    for (const Mode mode : tensor.modes)
    {
        auto [it, isNew] = m_holders.try_emplace(mode, std::array<uint32_t, 2>{id, NONE});
        if (!isNew)
        {
            NS_ASSERT_MSG(it->second[1] == NONE, "A mode joins at most two legs");
            it->second[1] = id;
        }
    }
    m_tensors.emplace(id, std::move(tensor));
    return id;
}

void
CuTensorNetBackend::Impl::Remove(uint32_t id)
{
    auto it = m_tensors.find(id);
    for (const Mode mode : it->second.modes)
    {
        auto& pair = m_holders.at(mode);
        if (pair[0] == id)
        {
            pair[0] = pair[1];
        }
        pair[1] = NONE;
        if (pair[0] == NONE)
        {
            m_holders.erase(mode);
        }
    }
    m_tensors.erase(it);
}

void
CuTensorNetBackend::Impl::GenerateMixed(std::shared_ptr<const QuantumTensorData> data,
                                        const std::vector<std::string>& qubits)
{
    Tensor tensor;
    tensor.data = std::move(data);
    tensor.extents.assign(2 * qubits.size(), 2);
    tensor.modes.resize(2 * qubits.size());
    for (std::size_t i = 0; i < qubits.size(); ++i)
    {
        const Legs legs{NewMode(), NewMode()};
        tensor.modes[i] = legs.bra;
        tensor.modes[qubits.size() + i] = legs.ket;
        m_legs[qubits[i]] = legs;
        m_owner[legs.ket] = qubits[i];
        m_owner[legs.bra] = qubits[i];
    }
    Add(std::move(tensor));
}

void
CuTensorNetBackend::Impl::GeneratePure(std::shared_ptr<const QuantumTensorData> data,
                                       const std::vector<std::string>& qubits)
{
    Tensor ket;
    Tensor bra;
    ket.data = data;
    bra.data = std::move(data);
    bra.conjugate = true;
    ket.extents.assign(qubits.size(), 2);
    bra.extents.assign(qubits.size(), 2);
    for (const auto& qubit : qubits)
    {
        const Legs legs{NewMode(), NewMode()};
        ket.modes.push_back(legs.ket);
        bra.modes.push_back(legs.bra);
        m_legs[qubit] = legs;
        m_owner[legs.ket] = qubit;
        m_owner[legs.bra] = qubit;
    }
    Add(std::move(ket));
    Add(std::move(bra));
}

void
CuTensorNetBackend::Impl::Apply(std::shared_ptr<const QuantumTensorData> matrix,
                                const std::vector<std::string>& qubits,
                                int64_t nKraus)
{
    Tensor ket;
    Tensor bra;
    ket.data = matrix;
    bra.data = std::move(matrix);
    bra.conjugate = true;
    for (const auto& qubit : qubits)
    {
        const Legs legs = m_legs.at(qubit);
        ket.modes.push_back(legs.ket);
        bra.modes.push_back(legs.bra);
        m_owner.erase(legs.ket);
        m_owner.erase(legs.bra);
    }
    for (const auto& qubit : qubits)
    {
        const Legs legs{NewMode(), NewMode()};
        ket.modes.push_back(legs.ket);
        bra.modes.push_back(legs.bra);
        m_legs[qubit] = legs;
        m_owner[legs.ket] = qubit;
        m_owner[legs.bra] = qubit;
    }
    ket.extents.assign(2 * qubits.size(), 2);
    if (nKraus > 0)
    {
        // The two tensors share the mode that runs over the Kraus operators.
        const Mode kraus = NewMode();
        ket.modes.push_back(kraus);
        bra.modes.push_back(kraus);
        ket.extents.push_back(nKraus);
    }
    bra.extents = ket.extents;
    Add(std::move(ket));
    Add(std::move(bra));
}

std::shared_ptr<const QuantumTensorData>
CuTensorNetBackend::Impl::GetMatrix(const std::string& gate, const QuantumTensorData& data)
{
    const QuantumTensorData* builtin = FindBuiltinGate(gate);
    NS_ABORT_MSG_IF(builtin && !data.empty() && data != *builtin,
                    "The gate name " << gate << " is built in and cannot be given another matrix");
    auto it = m_matrices.find(gate);
    if (it != m_matrices.end())
    {
        NS_ABORT_MSG_IF(!data.empty() && data != *it->second,
                        "The gate " << gate << " was applied before with a different matrix");
        return it->second;
    }
    NS_ABORT_MSG_IF(!builtin && data.empty(), "No matrix given for the unknown gate " << gate);
    return m_matrices[gate] = Share(builtin ? *builtin : data);
}

CuTensorNetBackend::Impl::Block
CuTensorNetBackend::Impl::FindBlock(const std::vector<std::string>& seeds) const
{
    Block block;
    std::unordered_set<uint32_t> seen;
    std::unordered_set<std::string> seenQubits;
    std::vector<uint32_t> pending;
    auto visit = [&](Mode mode) {
        for (const uint32_t id : m_holders.at(mode))
        {
            if (id != NONE && seen.insert(id).second)
            {
                pending.push_back(id);
            }
        }
    };
    // The ket leg and the bra leg of a qubit belong together, although no
    // tensor may join them.
    auto addQubit = [&](const std::string& qubit) {
        if (seenQubits.insert(qubit).second)
        {
            block.qubits.push_back(qubit);
            const Legs legs = m_legs.at(qubit);
            visit(legs.ket);
            visit(legs.bra);
        }
    };
    for (const auto& seed : seeds)
    {
        addQubit(seed);
    }
    while (!pending.empty())
    {
        const uint32_t id = pending.back();
        pending.pop_back();
        block.tensors.push_back(id);
        for (const Mode mode : m_tensors.at(id).modes)
        {
            auto owner = m_owner.find(mode);
            if (owner != m_owner.end())
            {
                addQubit(owner->second);
            }
            else
            {
                visit(mode);
            }
        }
    }
    return block;
}

QuantumTensorData
CuTensorNetBackend::Impl::Contract(const std::vector<const Tensor*>& tensors,
                                   const std::vector<Mode>& output)
{
#ifdef QUANTUM_HAVE_CUTENSORNET
    ++m_nContractions;
    NS_LOG_LOGIC("Contracting " << tensors.size() << " tensors into one with " << output.size()
                                << " legs");
    return Gpu::Get().Contract(tensors, output);
#else
    NS_ABORT_MSG("This build of the quantum module has no cuTensorNet");
    return {};
#endif
}

const Tensor&
CuTensorNetBackend::Impl::Collapse(const Block& block)
{
    if (block.tensors.size() == 1 && !m_tensors.at(block.tensors[0]).conjugate)
    {
        return m_tensors.at(block.tensors[0]);
    }
    Tensor dense;
    dense.extents.assign(2 * block.qubits.size(), 2);
    dense.modes.resize(2 * block.qubits.size());
    for (std::size_t i = 0; i < block.qubits.size(); ++i)
    {
        const Legs legs = m_legs.at(block.qubits[i]);
        dense.modes[i] = legs.bra;
        dense.modes[block.qubits.size() + i] = legs.ket;
    }
    std::vector<const Tensor*> tensors;
    tensors.reserve(block.tensors.size());
    for (const uint32_t id : block.tensors)
    {
        tensors.push_back(&m_tensors.at(id));
    }
    dense.data = Share(Contract(tensors, dense.modes));
    for (const uint32_t id : block.tensors)
    {
        Remove(id);
    }
    return m_tensors.at(Add(std::move(dense)));
}

QuantumTensorData
CuTensorNetBackend::Impl::ReduceBlock(const Block& block,
                                      const std::vector<std::string>& keep,
                                      const std::string* zero,
                                      uint32_t maxDense)
{
    const std::size_t nKeep = keep.size();
    std::unordered_map<std::string, std::size_t> rank;
    for (std::size_t i = 0; i < nKeep; ++i)
    {
        rank[keep[i]] = i;
    }

    if (block.qubits.size() > maxDense)
    {
        // The block is too large for one tensor: contract the network of
        // this query, with the legs of the other qubits joined.
        std::vector<Tensor> extra;
        std::vector<Mode> output(2 * nKeep);
        for (const auto& qubit : block.qubits)
        {
            Legs legs = m_legs.at(qubit);
            if (zero && qubit == *zero)
            {
                const Mode projected = NewMode();
                extra.push_back({{legs.ket, projected}, {2, 2}, m_projector, false});
                legs.ket = projected;
            }
            auto it = rank.find(qubit);
            if (it != rank.end())
            {
                output[it->second] = legs.bra;
                output[nKeep + it->second] = legs.ket;
            }
            else
            {
                extra.push_back({{legs.ket, legs.bra}, {2, 2}, m_identity, false});
            }
        }
        std::vector<const Tensor*> tensors;
        tensors.reserve(block.tensors.size() + extra.size());
        for (const uint32_t id : block.tensors)
        {
            tensors.push_back(&m_tensors.at(id));
        }
        for (const auto& tensor : extra)
        {
            tensors.push_back(&tensor);
        }
        return Contract(tensors, output);
    }

    // The block is one tensor: sum its entries on the host.
    const Tensor& dense = Collapse(block);
    std::unordered_map<Mode, unsigned> position;
    for (std::size_t i = 0; i < dense.modes.size(); ++i)
    {
        position[dense.modes[i]] = static_cast<unsigned>(i);
    }

    /// Where the two legs of a qubit are in the tensor.
    struct Bits
    {
        unsigned ket; //!< Position of the ket leg
        unsigned bra; //!< Position of the bra leg
    };

    std::vector<Bits> kept(nKeep);
    std::vector<Bits> traced;
    std::size_t zeroMask = 0;
    for (const auto& qubit : block.qubits)
    {
        const Legs legs = m_legs.at(qubit);
        const Bits bits{position.at(legs.ket), position.at(legs.bra)};
        auto it = rank.find(qubit);
        if (it != rank.end())
        {
            kept[it->second] = bits;
            continue;
        }
        traced.push_back(bits);
        if (zero && qubit == *zero)
        {
            zeroMask |= std::size_t{1} << bits.ket;
        }
    }
    QuantumTensorData result(std::size_t{1} << (2 * nKeep));
    const QuantumTensorData& entries = *dense.data;
    for (std::size_t index = 0; index < entries.size(); ++index)
    {
        // An entry counts if the two legs of every other qubit agree, and if
        // the projected qubit is in |0>.
        bool counts = (index & zeroMask) == 0;
        for (std::size_t i = 0; counts && i < traced.size(); ++i)
        {
            counts = ((index >> traced[i].ket) & 1) == ((index >> traced[i].bra) & 1);
        }
        if (!counts)
        {
            continue;
        }
        std::size_t target = 0;
        for (std::size_t i = 0; i < nKeep; ++i)
        {
            target |= ((index >> kept[i].bra) & 1) << i;
            target |= ((index >> kept[i].ket) & 1) << (nKeep + i);
        }
        result[target] += entries[index];
    }
    return result;
}

QuantumTensorData
CuTensorNetBackend::Impl::Reduce(const std::vector<std::string>& keep,
                                 const std::string* zero,
                                 uint32_t maxDense)
{
    std::vector<std::string> seeds = keep;
    if (zero)
    {
        seeds.push_back(*zero);
    }
    // Qubits of different blocks are independent: reduce block by block.
    std::vector<QuantumTensorData> parts;
    std::vector<std::vector<std::size_t>> ranks;
    std::unordered_set<std::string> done;
    for (const auto& seed : seeds)
    {
        if (done.count(seed))
        {
            continue;
        }
        const Block block = FindBlock({seed});
        done.insert(block.qubits.begin(), block.qubits.end());
        const std::unordered_set<std::string> members(block.qubits.begin(), block.qubits.end());
        std::vector<std::string> keepHere;
        std::vector<std::size_t> ranksHere;
        for (std::size_t i = 0; i < keep.size(); ++i)
        {
            if (members.count(keep[i]))
            {
                keepHere.push_back(keep[i]);
                ranksHere.push_back(i);
            }
        }
        const bool zeroHere = zero && members.count(*zero);
        parts.push_back(ReduceBlock(block, keepHere, zeroHere ? zero : nullptr, maxDense));
        ranks.push_back(std::move(ranksHere));
    }
    if (parts.size() == 1)
    {
        return parts[0];
    }

    // The density matrix of independent qubits is the product of the parts.
    const std::size_t n = keep.size();
    QuantumTensorData result(std::size_t{1} << (2 * n));
    for (std::size_t index = 0; index < result.size(); ++index)
    {
        QuantumTensorData::value_type value = 1;
        for (std::size_t p = 0; p < parts.size(); ++p)
        {
            const std::size_t m = ranks[p].size();
            std::size_t source = 0;
            for (std::size_t i = 0; i < m; ++i)
            {
                source |= ((index >> ranks[p][i]) & 1) << i;
                source |= ((index >> (n + ranks[p][i])) & 1) << (m + i);
            }
            value *= parts[p][source];
        }
        result[index] = value;
    }
    return result;
}

void
CuTensorNetBackend::Impl::Trace(const std::string& qubit)
{
    const Legs legs = m_legs.at(qubit);
    m_legs.erase(qubit);
    m_owner.erase(legs.ket);
    m_owner.erase(legs.bra);
    Add({{legs.ket, legs.bra}, {2, 2}, m_identity, false});
    if (m_tensors.size() >= m_sweepAt)
    {
        Sweep();
    }
}

void
CuTensorNetBackend::Impl::Sweep()
{
    std::vector<std::string> qubits;
    qubits.reserve(m_legs.size());
    for (const auto& [qubit, legs] : m_legs)
    {
        qubits.push_back(qubit);
    }
    const Block alive = FindBlock(qubits);
    const std::unordered_set<uint32_t> used(alive.tensors.begin(), alive.tensors.end());
    std::vector<uint32_t> unused;
    for (const auto& [id, tensor] : m_tensors)
    {
        if (!used.count(id))
        {
            unused.push_back(id);
        }
    }
    for (const uint32_t id : unused)
    {
        Remove(id);
    }
    NS_LOG_LOGIC("Dropped " << unused.size() << " tensors that no qubit depends on");
    m_sweepAt = std::max<std::size_t>(256, 2 * m_tensors.size());
}

void
CuTensorNetBackend::Impl::Compact(uint32_t maxDense)
{
    std::unordered_set<std::string> done;
    std::vector<std::string> qubits;
    qubits.reserve(m_legs.size());
    for (const auto& [qubit, legs] : m_legs)
    {
        qubits.push_back(qubit);
    }
    for (const auto& qubit : qubits)
    {
        if (done.count(qubit))
        {
            continue;
        }
        const Block block = FindBlock({qubit});
        done.insert(block.qubits.begin(), block.qubits.end());
        if (block.qubits.size() <= maxDense)
        {
            Collapse(block);
        }
    }
    Sweep();
}

TypeId
CuTensorNetBackend::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::CuTensorNetBackend")
            .SetParent<QuantumBackend>()
            .SetGroupName("Quantum")
            .AddConstructor<CuTensorNetBackend>()
            .AddAttribute("MaxDenseQubits",
                          "A block of entangled qubits of at most this size is kept as one "
                          "tensor after a query, which has 4^n entries for n qubits. A larger "
                          "block stays a network that every query contracts.",
                          UintegerValue(8),
                          MakeUintegerAccessor(&CuTensorNetBackend::m_maxDenseQubits),
                          MakeUintegerChecker<uint32_t>(0, 14));
    return tid;
}

CuTensorNetBackend::CuTensorNetBackend()
    : m_impl(std::make_unique<Impl>())
{
    NS_LOG_FUNCTION(this);
#ifdef QUANTUM_HAVE_CUTENSORNET
    NS_ABORT_MSG_UNLESS(IsAvailable(),
                        "CuTensorNetBackend sees no GPU; check CUDA_VISIBLE_DEVICES");
#else
    NS_ABORT_MSG("CuTensorNetBackend needs cuTensorNet, and this build of the quantum module "
                 "has none. Configure ns-3 with -DCUTENSORNET_ROOT=<directory of cuQuantum>; "
                 "see contrib/quantum/README.md");
#endif
}

CuTensorNetBackend::~CuTensorNetBackend()
{
    NS_LOG_FUNCTION(this);
}

bool
CuTensorNetBackend::IsAvailable()
{
#ifdef QUANTUM_HAVE_CUTENSORNET
    int nDevices = 0;
    return cudaGetDeviceCount(&nDevices) == cudaSuccess && nDevices > 0;
#else
    return false;
#endif
}

std::size_t
CuTensorNetBackend::GetNTensors() const
{
    return m_impl->GetNTensors();
}

uint64_t
CuTensorNetBackend::GetNContractions() const
{
    return m_impl->GetNContractions();
}

void
CuTensorNetBackend::DoGenerateQubitsPure(const QuantumTensorData& data,
                                         const std::vector<std::string>& qubits)
{
    const std::size_t n = qubits.size();
    NS_ABORT_MSG_IF(data.size() != std::size_t{1} << n,
                    "A state vector of " << n << " qubits has " << (std::size_t{1} << n)
                                         << " entries, got " << data.size());
    if (n > m_maxDenseQubits)
    {
        m_impl->GeneratePure(Share(data), qubits);
        return;
    }
    // A small state is stored as its density matrix, one tensor.
    QuantumTensorData matrix(data.size() * data.size());
    for (std::size_t ket = 0; ket < data.size(); ++ket)
    {
        for (std::size_t bra = 0; bra < data.size(); ++bra)
        {
            matrix[(ket << n) + bra] = data[ket] * std::conj(data[bra]);
        }
    }
    m_impl->GenerateMixed(Share(matrix), qubits);
}

void
CuTensorNetBackend::DoGenerateQubitsMixed(const QuantumTensorData& data,
                                          const std::vector<std::string>& qubits)
{
    NS_ABORT_MSG_IF(data.size() != std::size_t{1} << (2 * qubits.size()),
                    "A density matrix of " << qubits.size() << " qubits has "
                                           << (std::size_t{1} << (2 * qubits.size()))
                                           << " entries, got " << data.size());
    m_impl->GenerateMixed(Share(data), qubits);
}

void
CuTensorNetBackend::DoApplyGate(const std::string& gate,
                                const QuantumTensorData& data,
                                const std::vector<std::string>& qubits)
{
    auto matrix = m_impl->GetMatrix(gate, data);
    NS_ABORT_MSG_IF(matrix->size() != std::size_t{1} << (2 * qubits.size()),
                    "The gate " << gate << " does not act on " << qubits.size() << " qubits");
    m_impl->Apply(std::move(matrix), qubits, 0);
}

void
CuTensorNetBackend::DoApplyOperation(const QuantumOperation& operation,
                                     const std::vector<std::string>& qubits)
{
    // One tensor with the legs (in_0 .. in_{n-1}, out_0 .. out_{n-1}, kraus).
    QuantumTensorData flat;
    for (const auto& kraus : operation.GetKrausOperators())
    {
        flat.insert(flat.end(), kraus.begin(), kraus.end());
    }
    m_impl->Apply(Share(flat), qubits, static_cast<int64_t>(operation.GetSize()));
}

double
CuTensorNetBackend::DoGetProbabilityOfZero(const std::string& qubit)
{
    // The probability of the outcome 0 is the trace of P0 rho.
    return m_impl->Reduce({}, &qubit, m_maxDenseQubits)[0].real();
}

void
CuTensorNetBackend::DoProject(const std::string& qubit, unsigned outcome, double probability)
{
    NS_ABORT_MSG_IF(probability <= 0.0,
                    "Cannot project the qubit " << qubit << " onto the impossible outcome "
                                                << outcome);
    QuantumTensorData projection =
        outcome ? QuantumMatrix::PROJECTOR_1 : QuantumMatrix::PROJECTOR_0;
    const double scale = 1 / std::sqrt(probability);
    for (auto& entry : projection)
    {
        entry *= scale;
    }
    m_impl->Apply(Share(projection), {qubit}, 0);
}

QuantumTensorData
CuTensorNetBackend::DoPeekDensityMatrix(const std::vector<std::string>& qubits)
{
    return m_impl->Reduce(qubits, nullptr, m_maxDenseQubits);
}

void
CuTensorNetBackend::DoPartialTrace(const std::vector<std::string>& qubits)
{
    for (const auto& qubit : qubits)
    {
        m_impl->Trace(qubit);
    }
}

void
CuTensorNetBackend::DoCompact()
{
    m_impl->Compact(m_maxDenseQubits);
}

} // namespace ns3
