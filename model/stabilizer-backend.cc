/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "stabilizer-backend.h"

#include "quantum-operation.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/random-variable-stream.h"
#include "ns3/uinteger.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <list>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("StabilizerBackend");

NS_OBJECT_ENSURE_REGISTERED(StabilizerBackend);

namespace
{

/// Largest difference at which two matrix entries count as equal.
constexpr double TOLERANCE = 1e-9;

/// Largest number of qubits of one gate or of one call that creates qubits.
constexpr unsigned MAX_LOCAL_QUBITS = 10;

/// What to do when the backend cannot represent something.
const std::string ADVICE = "; use ns3::TensorNetworkBackend, which takes any state and gate";

/// The powers of the imaginary unit.
const std::complex<double> UNITS[4]{{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

/**
 * Compute the parity of the set bits of a word.
 *
 * @param bits The word.
 * @return True if an odd number of bits is set.
 */
inline bool
Parity(uint64_t bits)
{
    return std::popcount(bits) & 1;
}

/**
 * Get the number of 64-bit words that hold a number of bits.
 *
 * @param bits The number of bits.
 * @return The number of words.
 */
inline std::size_t
WordsFor(std::size_t bits)
{
    return (bits + 63) / 64;
}

/**
 * A Pauli operator on a few qubits: i^phase X^x Z^z, where bit j of x and of z
 * refers to qubit j and X^x Z^z is the product of X^x_j Z^z_j over the qubits.
 */
struct LocalPauli
{
    uint32_t x{0};    //!< Qubits with an X factor
    uint32_t z{0};    //!< Qubits with a Z factor
    uint8_t phase{0}; //!< Exponent of the imaginary unit, modulo 4
};

/**
 * Multiply two Pauli operators.
 *
 * @param a The left factor.
 * @param b The right factor.
 * @return The product a b.
 */
LocalPauli
Multiply(const LocalPauli& a, const LocalPauli& b)
{
    // Moving X^b.x to the left of Z^a.z gives one sign per shared qubit.
    return {a.x ^ b.x,
            a.z ^ b.z,
            static_cast<uint8_t>((a.phase + b.phase + (Parity(a.z & b.x) ? 2 : 0)) & 3)};
}

/**
 * Recognize a matrix as a Pauli operator.
 *
 * @param matrix The matrix, row by row.
 * @param n Number of qubits.
 * @param [out] pauli The operator, if the matrix is one.
 * @return True if the matrix is a Pauli operator times a power of i.
 */
bool
Identify(const QuantumTensorData& matrix, unsigned n, LocalPauli& pauli)
{
    const uint32_t dim = 1U << n;
    // X^x Z^z maps |c> to (-1)^(z.c) |c + x>, so column 0 gives x and the phase.
    uint32_t x = dim;
    for (uint32_t row = 0; row < dim && x == dim; ++row)
    {
        if (std::abs(matrix[std::size_t{row} * dim]) > 0.5)
        {
            x = row;
        }
    }
    if (x == dim)
    {
        return false;
    }
    const std::complex<double> unit = matrix[std::size_t{x} * dim];
    unsigned phase = 4;
    for (unsigned k = 0; k < 4; ++k)
    {
        if (std::abs(unit - UNITS[k]) < TOLERANCE)
        {
            phase = k;
        }
    }
    if (phase == 4)
    {
        return false;
    }
    uint32_t z = 0;
    for (unsigned j = 0; j < n; ++j)
    {
        const uint32_t col = 1U << j;
        if (std::abs(matrix[(x ^ col) * dim + col] + unit) < TOLERANCE)
        {
            z |= col;
        }
    }
    for (uint32_t col = 0; col < dim; ++col)
    {
        for (uint32_t row = 0; row < dim; ++row)
        {
            const std::complex<double> expected =
                row != (col ^ x) ? 0.0 : (Parity(z & col) ? -unit : unit);
            if (std::abs(matrix[row * dim + col] - expected) > TOLERANCE)
            {
                return false;
            }
        }
    }
    pauli = {x, z, static_cast<uint8_t>(phase)};
    return true;
}

/**
 * A Clifford gate, described by what it does to the Pauli operators.
 */
struct CliffordGate
{
    unsigned nQubits{0}; //!< Number of qubits the gate acts on
    /// U P U^dagger for P = X^x Z^z, at the index x + 2^n z.
    std::vector<LocalPauli> images;
};

/**
 * Recognize a unitary matrix as a Clifford gate.
 *
 * @param matrix The matrix U, row by row.
 * @param n Number of qubits.
 * @param [out] gate The gate, if the matrix is one.
 * @return True if U maps every Pauli operator to a Pauli operator.
 */
bool
MakeClifford(const QuantumTensorData& matrix, unsigned n, CliffordGate& gate)
{
    const uint32_t dim = 1U << n;
    std::vector<LocalPauli> imageX(n);
    std::vector<LocalPauli> imageZ(n);
    QuantumTensorData conjugated(std::size_t{dim} * dim);
    for (unsigned j = 0; j < n; ++j)
    {
        const uint32_t bit = 1U << j;
        for (const bool isZ : {false, true})
        {
            // U P U^dagger, with (U X_j)[r][a] = U[r][a + bit] and
            // (U Z_j)[r][a] = U[r][a] (-1)^a_j.
            for (uint32_t row = 0; row < dim; ++row)
            {
                for (uint32_t col = 0; col < dim; ++col)
                {
                    std::complex<double> sum = 0;
                    for (uint32_t a = 0; a < dim; ++a)
                    {
                        const std::complex<double> left =
                            isZ ? ((a & bit) ? -matrix[row * dim + a] : matrix[row * dim + a])
                                : matrix[row * dim + (a ^ bit)];
                        sum += left * std::conj(matrix[col * dim + a]);
                    }
                    conjugated[row * dim + col] = sum;
                }
            }
            if (!Identify(conjugated, n, isZ ? imageZ[j] : imageX[j]))
            {
                return false;
            }
        }
    }

    gate.nQubits = n;
    gate.images.resize(std::size_t{1} << (2 * n));
    for (uint32_t index = 0; index < gate.images.size(); ++index)
    {
        LocalPauli image;
        for (unsigned j = 0; j < n; ++j)
        {
            if (index >> j & 1)
            {
                image = Multiply(image, imageX[j]);
            }
            if (index >> (n + j) & 1)
            {
                image = Multiply(image, imageZ[j]);
            }
        }
        gate.images[index] = image;
    }
    return true;
}

/**
 * A Pauli operator on the qubits of a block, in the form of LocalPauli but
 * for any number of qubits.
 */
struct PauliRow
{
    /**
     * Create the identity.
     * @param words Number of words of the bit vectors.
     */
    explicit PauliRow(std::size_t words = 0)
        : x(words),
          z(words)
    {
    }

    /**
     * Check for an X factor.
     * @param column The qubit.
     * @return True if the operator has X or Y on the qubit.
     */
    bool GetX(std::size_t column) const
    {
        return x[column >> 6] >> (column & 63) & 1;
    }

    /**
     * Check for a Z factor.
     * @param column The qubit.
     * @return True if the operator has Z or Y on the qubit.
     */
    bool GetZ(std::size_t column) const
    {
        return z[column >> 6] >> (column & 63) & 1;
    }

    /**
     * Set the factors on one qubit.
     *
     * @param column The qubit.
     * @param xBit Whether there is an X factor.
     * @param zBit Whether there is a Z factor.
     */
    void Set(std::size_t column, bool xBit, bool zBit)
    {
        const uint64_t mask = uint64_t{1} << (column & 63);
        x[column >> 6] = xBit ? (x[column >> 6] | mask) : (x[column >> 6] & ~mask);
        z[column >> 6] = zBit ? (z[column >> 6] | mask) : (z[column >> 6] & ~mask);
    }

    /**
     * Multiply by another operator from the right.
     * @param other The right factor.
     */
    void Multiply(const PauliRow& other)
    {
        bool sign = false;
        for (std::size_t w = 0; w < x.size(); ++w)
        {
            sign ^= Parity(z[w] & other.x[w]);
            x[w] ^= other.x[w];
            z[w] ^= other.z[w];
        }
        phase = (phase + other.phase + (sign ? 2 : 0)) & 3;
    }

    /**
     * Check whether the operator acts on no qubit.
     * @return True if the operator is the identity times a power of i.
     */
    bool IsIdentity() const
    {
        return std::all_of(x.begin(), x.end(), [](uint64_t w) { return w == 0; }) &&
               std::all_of(z.begin(), z.end(), [](uint64_t w) { return w == 0; });
    }

    std::vector<uint64_t> x; //!< Qubits with an X factor
    std::vector<uint64_t> z; //!< Qubits with a Z factor
    uint8_t phase{0};        //!< Exponent of the imaginary unit, modulo 4
};

/// What a measurement of one qubit in the computational basis will find.
struct Forecast
{
    /// The three cases of a measurement.
    enum Kind
    {
        RANDOM,     //!< A generator anticommutes with Z on the qubit: 0 or 1, evenly
        DETERMINED, //!< Z on the qubit is, up to a sign, a product of generators
        FREE,       //!< Z on the qubit is independent of the generators: 0 or 1, evenly
    };

    Kind kind{RANDOM};             //!< The case
    std::vector<std::size_t> rows; //!< DETERMINED: the generators whose product is +-Z
    bool negative{false};          //!< DETERMINED: whether that product is -Z
    double probability0{0.5};      //!< Probability of the outcome 0
};

/**
 * A group of qubits that may be entangled with each other and are independent
 * of all other qubits.
 *
 * The rows are independent, commuting Pauli operators g_1 .. g_r, r <= k for k
 * qubits. For a sign pattern s in {0,1}^r let rho_s be the state stabilized by
 * (-1)^s_i g_i, that is 2^-k times the product of (1 + (-1)^s_i g_i). The
 * state of the block is the mixture of the rho_s with the probabilities
 * weights[s]. An empty table means that the pattern 0 is certain.
 */
struct Block
{
    /**
     * Multiply one row by another. The sign patterns follow: the new row has
     * the sign s_into + s_by.
     *
     * @param into Index of the row to change.
     * @param by Index of the row to multiply with.
     */
    void MultiplyRow(std::size_t into, std::size_t by)
    {
        rows[into].Multiply(rows[by]);
        if (weights.empty())
        {
            return;
        }
        const std::size_t intoBit = std::size_t{1} << into;
        const std::size_t byBit = std::size_t{1} << by;
        for (std::size_t s = 0; s < weights.size(); ++s)
        {
            if ((s & byBit) && !(s & intoBit))
            {
                std::swap(weights[s], weights[s | intoBit]);
            }
        }
    }

    /**
     * Remove a row, summing over its sign. The last row takes its place.
     *
     * @param index Index of the row.
     */
    void RemoveRow(std::size_t index)
    {
        const std::size_t last = rows.size() - 1;
        if (!weights.empty())
        {
            if (index != last)
            {
                const std::size_t a = std::size_t{1} << index;
                const std::size_t b = std::size_t{1} << last;
                for (std::size_t s = 0; s < weights.size(); ++s)
                {
                    if ((s & a) && !(s & b))
                    {
                        std::swap(weights[s], weights[s ^ a ^ b]);
                    }
                }
            }
            const std::size_t half = weights.size() / 2;
            for (std::size_t s = 0; s < half; ++s)
            {
                weights[s] += weights[s + half];
            }
            weights.resize(half);
        }
        if (index != last)
        {
            std::swap(rows[index], rows[last]);
        }
        rows.pop_back();
    }

    /**
     * Remove a qubit on which no row acts any more. The last qubit takes its
     * column.
     *
     * @param column Column of the qubit.
     */
    void RemoveColumn(std::size_t column)
    {
        const std::size_t last = qubits.size() - 1;
        for (auto& row : rows)
        {
            const bool xBit = row.GetX(last);
            const bool zBit = row.GetZ(last);
            row.Set(last, false, false);
            if (column != last)
            {
                row.Set(column, xBit, zBit);
            }
        }
        qubits[column] = qubits[last];
        qubits.pop_back();
        const std::size_t words = WordsFor(qubits.size());
        for (auto& row : rows)
        {
            row.x.resize(words);
            row.z.resize(words);
        }
    }

    /**
     * Discard a qubit: keep the stabilizers that do not act on it.
     *
     * @param column Column of the qubit.
     */
    void TraceColumn(std::size_t column)
    {
        // Leave at most one row with X on the qubit, and one more with Z.
        const std::size_t none = rows.size();
        std::size_t withX = none;
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            if (rows[i].GetX(column))
            {
                if (withX == none)
                {
                    withX = i;
                }
                else
                {
                    MultiplyRow(i, withX);
                }
            }
        }
        std::size_t withZ = none;
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            if (i != withX && rows[i].GetZ(column))
            {
                if (withZ == none)
                {
                    withZ = i;
                }
                else
                {
                    MultiplyRow(i, withZ);
                }
            }
        }
        // Remove the higher index first: removing a row moves the last one.
        for (const std::size_t index : {std::max(withX, withZ), std::min(withX, withZ)})
        {
            if (index != none)
            {
                RemoveRow(index);
            }
        }
        RemoveColumn(column);
        Simplify();
    }

    /**
     * Apply a Clifford gate.
     *
     * @param gate The gate.
     * @param columns Columns of the qubits the gate acts on.
     */
    void Conjugate(const CliffordGate& gate, const std::vector<std::size_t>& columns)
    {
        const unsigned n = gate.nQubits;
        for (auto& row : rows)
        {
            uint32_t index = 0;
            for (unsigned j = 0; j < n; ++j)
            {
                index |= static_cast<uint32_t>(row.GetX(columns[j])) << j;
                index |= static_cast<uint32_t>(row.GetZ(columns[j])) << (n + j);
            }
            if (index == 0)
            {
                continue;
            }
            const LocalPauli& image = gate.images[index];
            for (unsigned j = 0; j < n; ++j)
            {
                row.Set(columns[j], image.x >> j & 1, image.z >> j & 1);
            }
            row.phase = (row.phase + image.phase) & 3;
        }
    }

    /**
     * Check whether a row anticommutes with a Pauli operator.
     *
     * @param index Index of the row.
     * @param pauli The operator.
     * @param columns Columns of the qubits the operator acts on.
     * @return True if the two anticommute.
     */
    bool Anticommutes(std::size_t index,
                      const LocalPauli& pauli,
                      const std::vector<std::size_t>& columns) const
    {
        bool result = false;
        for (std::size_t j = 0; j < columns.size(); ++j)
        {
            result ^= (rows[index].GetX(columns[j]) && (pauli.z >> j & 1)) !=
                      (rows[index].GetZ(columns[j]) && (pauli.x >> j & 1));
        }
        return result;
    }

    /**
     * Write the table of sign patterns out, if it is not.
     */
    void Materialize()
    {
        if (weights.empty())
        {
            weights.assign(std::size_t{1} << rows.size(), 0.0);
            weights[0] = 1.0;
        }
    }

    /**
     * Drop the table of sign patterns if one pattern is certain, moving its
     * signs into the rows.
     */
    void Simplify()
    {
        for (std::size_t s = 0; s < weights.size(); ++s)
        {
            if (weights[s] > 1 - 1e-12)
            {
                for (std::size_t i = 0; i < rows.size(); ++i)
                {
                    if (s >> i & 1)
                    {
                        rows[i].phase ^= 2;
                    }
                }
                weights.clear();
                return;
            }
        }
    }

    /**
     * Predict the measurement of one qubit.
     *
     * @param column Column of the qubit.
     * @return The case and the probability of the outcome 0.
     */
    Forecast Predict(std::size_t column) const
    {
        Forecast forecast;
        const std::size_t r = rows.size();
        for (const auto& row : rows)
        {
            if (row.GetX(column))
            {
                return forecast;
            }
        }

        // Is Z on the qubit a product of rows? Bring a copy of the rows to
        // echelon form and reduce Z with it, recording which rows are used.
        const std::size_t k = qubits.size();
        const std::size_t tagWords = std::max<std::size_t>(1, WordsFor(r));
        std::vector<PauliRow> work = rows;
        std::vector<std::vector<uint64_t>> tags(r, std::vector<uint64_t>(tagWords));
        for (std::size_t i = 0; i < r; ++i)
        {
            tags[i][i >> 6] |= uint64_t{1} << (i & 63);
        }
        PauliRow target(WordsFor(k));
        target.Set(column, false, true);
        std::vector<uint64_t> targetTag(tagWords);
        std::size_t next = 0;
        for (std::size_t bit = 0; bit < 2 * k && next < r; ++bit)
        {
            const bool isZ = bit >= k;
            const std::size_t c = isZ ? bit - k : bit;
            auto has = [isZ, c](const PauliRow& row) { return isZ ? row.GetZ(c) : row.GetX(c); };
            std::size_t pivot = next;
            while (pivot < r && !has(work[pivot]))
            {
                ++pivot;
            }
            if (pivot == r)
            {
                continue;
            }
            std::swap(work[next], work[pivot]);
            std::swap(tags[next], tags[pivot]);
            for (std::size_t i = next + 1; i < r; ++i)
            {
                if (has(work[i]))
                {
                    work[i].Multiply(work[next]);
                    for (std::size_t w = 0; w < tagWords; ++w)
                    {
                        tags[i][w] ^= tags[next][w];
                    }
                }
            }
            if (has(target))
            {
                target.Multiply(work[next]);
                for (std::size_t w = 0; w < tagWords; ++w)
                {
                    targetTag[w] ^= tags[next][w];
                }
            }
            ++next;
        }
        if (!target.IsIdentity())
        {
            forecast.kind = Forecast::FREE;
            return forecast;
        }

        // Z times the product of the used rows is i^phase, so that product is
        // Z for phase 0 and -Z for phase 2.
        forecast.kind = Forecast::DETERMINED;
        forecast.negative = target.phase == 2;
        for (std::size_t i = 0; i < r; ++i)
        {
            if (targetTag[i >> 6] >> (i & 63) & 1)
            {
                forecast.rows.push_back(i);
            }
        }
        if (weights.empty())
        {
            forecast.probability0 = forecast.negative ? 0.0 : 1.0;
        }
        else
        {
            std::size_t mask = 0;
            for (const std::size_t i : forecast.rows)
            {
                mask |= std::size_t{1} << i;
            }
            forecast.probability0 = 0;
            for (std::size_t s = 0; s < weights.size(); ++s)
            {
                if (Parity(s & mask) == forecast.negative)
                {
                    forecast.probability0 += weights[s];
                }
            }
        }
        return forecast;
    }

    std::vector<std::string> qubits; //!< Name of the qubit of each column
    std::vector<PauliRow> rows;      //!< The stabilizer generators
    std::vector<double> weights;     //!< Probability of each sign pattern, or empty
};

} // namespace

/**
 * The blocks of the stabilizer backend and the operations on them.
 */
class StabilizerBackend::Impl
{
  public:
    /// Position of a block in the list of blocks.
    using BlockIt = std::list<Block>::iterator;

    /// Where a qubit is.
    struct Where
    {
        BlockIt block;         //!< Its block
        std::size_t column{0}; //!< Its column in the block
    };

    /**
     * Constructor.
     * @param maxExact The MaxExactGenerators attribute of the backend.
     */
    explicit Impl(const uint32_t& maxExact)
        : m_random(CreateObject<UniformRandomVariable>()),
          m_maxExact(maxExact)
    {
    }

    /**
     * Create qubits in the state of a density matrix.
     *
     * @param rho The density matrix, row by row.
     * @param qubits Names of the qubits.
     */
    void Generate(const QuantumTensorData& rho, const std::vector<std::string>& qubits);

    /**
     * Bring qubits into one block.
     *
     * @param qubits Names of the qubits.
     * @param [out] columns Column of each qubit in the block.
     * @return The block.
     */
    BlockIt Gather(const std::vector<std::string>& qubits, std::vector<std::size_t>& columns);

    /**
     * Move the qubits of a block to the end of another block.
     *
     * @param target The block that grows.
     * @param other The block that disappears.
     */
    void Append(BlockIt target, BlockIt other);

    /**
     * Replace the probabilities of the sign patterns of a block by one sample.
     * @param block The block.
     */
    void Collapse(Block& block);

    /**
     * Record that a column of a block changed its qubit, and delete the block
     * if it has no qubit left.
     *
     * @param block The block.
     * @param column The column.
     */
    void Update(BlockIt block, std::size_t column);

    /**
     * Get a gate, recognizing it as a Clifford gate on first use.
     *
     * @param name Name of the gate.
     * @param data Matrix of the gate; ignored for a built-in gate.
     * @return The gate.
     */
    const CliffordGate& GetGate(const std::string& name, const QuantumTensorData& data);

    /**
     * Compute the reduced density matrix of some qubits of one block.
     *
     * @param block A copy of the block.
     * @param wanted Names of the qubits; bit j of an index refers to wanted[j].
     * @return The density matrix, row by row.
     */
    static QuantumTensorData Reduce(Block block, const std::vector<std::string>& wanted);

    std::list<Block> m_blocks;                           //!< The blocks
    std::unordered_map<std::string, Where> m_where;      //!< Position of each qubit
    std::map<std::string, CliffordGate> m_gates;         //!< Gates used so far
    std::map<std::string, QuantumTensorData> m_gateData; //!< Matrix of each custom gate
    Ptr<UniformRandomVariable> m_random;                 //!< Draws the samples
    const uint32_t& m_maxExact;                          //!< Largest rank of an exact block
    std::string m_forecastQubit;                         //!< Qubit of the stored forecast
    Forecast m_forecast;                                 //!< Forecast of its measurement
};

void
StabilizerBackend::Impl::Generate(const QuantumTensorData& rho,
                                  const std::vector<std::string>& qubits)
{
    const unsigned n = qubits.size();
    NS_ABORT_MSG_IF(n > MAX_LOCAL_QUBITS,
                    "The stabilizer backend creates at most " << MAX_LOCAL_QUBITS
                                                              << " qubits in one call");
    const uint32_t dim = 1U << n;
    // tr(rho P) for P = i^phase X^x Z^z.
    auto expectation = [&rho, dim](const LocalPauli& pauli) {
        std::complex<double> sum = 0;
        for (uint32_t c = 0; c < dim; ++c)
        {
            const std::complex<double>& entry = rho[c * dim + (c ^ pauli.x)];
            sum += Parity(pauli.z & c) ? -entry : entry;
        }
        return sum * UNITS[pauli.phase];
    };

    // The state must be a combination of commuting Pauli operators: then it is
    // a stabilizer state, or a mixture of the stabilizer states that one set
    // of generators gives with different signs. Collect such generators.
    const std::string name = n == 1 ? qubits[0] : qubits[0] + ", ...";
    std::vector<LocalPauli> generators;
    std::vector<uint64_t> basis;
    for (uint32_t z = 0; z < dim; ++z)
    {
        for (uint32_t x = 0; x < dim; ++x)
        {
            // The Hermitian operator with these factors: Y = i X Z.
            const LocalPauli pauli{x, z, static_cast<uint8_t>(std::popcount(x & z) & 3)};
            if ((x | z) == 0 || std::abs(expectation(pauli)) < TOLERANCE)
            {
                continue;
            }
            uint64_t vector = x | (uint64_t{z} << n);
            for (const uint64_t b : basis)
            {
                vector = std::min(vector, vector ^ b);
            }
            if (vector == 0)
            {
                continue;
            }
            for (const auto& g : generators)
            {
                NS_ABORT_MSG_IF(Parity((g.x & z) ^ (g.z & x)),
                                "The state of " << name << " is not a stabilizer state, nor one "
                                                << "under Pauli errors, so the stabilizer "
                                                << "backend cannot hold it" << ADVICE);
            }
            basis.push_back(vector);
            generators.push_back(pauli);
        }
    }

    // The probability of each sign pattern is the Walsh-Hadamard transform of
    // the expectation values of the group that the generators span.
    const std::size_t r = generators.size();
    std::vector<double> weights(std::size_t{1} << r);
    std::vector<LocalPauli> products(weights.size());
    for (std::size_t t = 1; t < products.size(); ++t)
    {
        products[t] = Multiply(products[t & (t - 1)], generators[std::countr_zero(t)]);
    }
    for (std::size_t t = 0; t < weights.size(); ++t)
    {
        weights[t] = expectation(products[t]).real();
    }
    for (std::size_t step = 1; step < weights.size(); step *= 2)
    {
        for (std::size_t s = 0; s < weights.size(); ++s)
        {
            if (!(s & step))
            {
                const double a = weights[s];
                const double b = weights[s | step];
                weights[s] = a + b;
                weights[s | step] = a - b;
            }
        }
    }
    double total = 0;
    for (auto& weight : weights)
    {
        weight /= static_cast<double>(weights.size());
        NS_ABORT_MSG_IF(weight < -TOLERANCE,
                        "The density matrix of " << name << " is not positive");
        weight = std::max(weight, 0.0);
        total += weight;
    }
    NS_ABORT_MSG_IF(std::abs(total - 1) > TOLERANCE,
                    "The density matrix of " << name << " does not have trace 1");

    m_blocks.emplace_back();
    const auto block = std::prev(m_blocks.end());
    block->qubits = qubits;
    for (const auto& g : generators)
    {
        PauliRow row(WordsFor(n));
        for (unsigned j = 0; j < n; ++j)
        {
            row.Set(j, g.x >> j & 1, g.z >> j & 1);
        }
        row.phase = g.phase;
        block->rows.push_back(row);
    }
    block->weights = weights;
    block->Simplify();
    if (r > m_maxExact)
    {
        Collapse(*block);
    }
    for (unsigned j = 0; j < n; ++j)
    {
        m_where[qubits[j]] = {block, j};
    }
}

void
StabilizerBackend::Impl::Collapse(Block& block)
{
    if (block.weights.empty())
    {
        return;
    }
    double sample = m_random->GetValue();
    std::size_t pattern = block.weights.size() - 1;
    for (std::size_t s = 0; s < block.weights.size(); ++s)
    {
        if (sample < block.weights[s])
        {
            pattern = s;
            break;
        }
        sample -= block.weights[s];
    }
    std::fill(block.weights.begin(), block.weights.end(), 0.0);
    block.weights[pattern] = 1.0;
    block.Simplify();
}

void
StabilizerBackend::Impl::Append(BlockIt target, BlockIt other)
{
    if (target->rows.size() + other->rows.size() > m_maxExact)
    {
        Collapse(*target);
        Collapse(*other);
    }
    if (!target->weights.empty() || !other->weights.empty())
    {
        target->Materialize();
        other->Materialize();
        std::vector<double> weights(target->weights.size() * other->weights.size());
        for (std::size_t s = 0; s < weights.size(); ++s)
        {
            weights[s] = target->weights[s % target->weights.size()] *
                         other->weights[s / target->weights.size()];
        }
        target->weights = std::move(weights);
    }

    const std::size_t offset = target->qubits.size();
    const std::size_t words = WordsFor(offset + other->qubits.size());
    for (auto& row : target->rows)
    {
        row.x.resize(words);
        row.z.resize(words);
    }
    for (const auto& row : other->rows)
    {
        PauliRow moved(words);
        for (std::size_t c = 0; c < other->qubits.size(); ++c)
        {
            moved.Set(offset + c, row.GetX(c), row.GetZ(c));
        }
        moved.phase = row.phase;
        target->rows.push_back(std::move(moved));
    }
    for (std::size_t c = 0; c < other->qubits.size(); ++c)
    {
        target->qubits.push_back(other->qubits[c]);
        m_where[other->qubits[c]] = {target, offset + c};
    }
    m_blocks.erase(other);
}

StabilizerBackend::Impl::BlockIt
StabilizerBackend::Impl::Gather(const std::vector<std::string>& qubits,
                                std::vector<std::size_t>& columns)
{
    // Grow the largest block, which moves the fewest qubits.
    auto target = m_where.at(qubits[0]).block;
    for (const auto& qubit : qubits)
    {
        const auto block = m_where.at(qubit).block;
        if (block->qubits.size() > target->qubits.size())
        {
            target = block;
        }
    }
    for (const auto& qubit : qubits)
    {
        const auto block = m_where.at(qubit).block;
        if (block != target)
        {
            Append(target, block);
        }
    }
    columns.clear();
    for (const auto& qubit : qubits)
    {
        columns.push_back(m_where.at(qubit).column);
    }
    return target;
}

void
StabilizerBackend::Impl::Update(BlockIt block, std::size_t column)
{
    if (block->qubits.empty())
    {
        m_blocks.erase(block);
    }
    else if (column < block->qubits.size())
    {
        m_where[block->qubits[column]] = {block, column};
    }
}

const CliffordGate&
StabilizerBackend::Impl::GetGate(const std::string& name, const QuantumTensorData& data)
{
    const QuantumTensorData* builtin = FindBuiltinGate(name);
    NS_ABORT_MSG_IF(builtin && !data.empty() && data != *builtin,
                    "The gate name " << name << " is built in and cannot be given another matrix");
    const auto it = m_gates.find(name);
    if (it != m_gates.end())
    {
        NS_ABORT_MSG_IF(!builtin && !data.empty() && data != m_gateData[name],
                        "The gate " << name << " was applied before with a different matrix");
        return it->second;
    }

    const QuantumTensorData& matrix = builtin ? *builtin : data;
    NS_ABORT_MSG_IF(matrix.empty(), "No matrix given for the unknown gate " << name);
    const unsigned nLegs = CountQubits(matrix.size());
    NS_ABORT_MSG_IF(nLegs % 2 != 0, "The matrix of the gate " << name << " is not square");
    NS_ABORT_MSG_IF(nLegs / 2 > MAX_LOCAL_QUBITS,
                    "The stabilizer backend takes gates on at most " << MAX_LOCAL_QUBITS
                                                                     << " qubits");
    CliffordGate gate;
    NS_ABORT_MSG_UNLESS(MakeClifford(matrix, nLegs / 2, gate),
                        "The gate " << name << " is not a Clifford gate, so the stabilizer "
                                    << "backend cannot apply it" << ADVICE);
    NS_LOG_LOGIC("Registering the gate " << name);
    if (!builtin)
    {
        m_gateData[name] = matrix;
    }
    return m_gates.emplace(name, std::move(gate)).first->second;
}

QuantumTensorData
StabilizerBackend::Impl::Reduce(Block block, const std::vector<std::string>& wanted)
{
    // Going down, the column that replaces a removed one was checked before.
    const std::unordered_set<std::string> keep(wanted.begin(), wanted.end());
    for (std::size_t column = block.qubits.size(); column-- > 0;)
    {
        if (!keep.count(block.qubits[column]))
        {
            block.TraceColumn(column);
        }
    }

    // The state is 2^-m times the sum, over the group that the rows span, of
    // each element times its expectation value.
    const unsigned m = wanted.size();
    std::vector<unsigned> bitOf(m);
    for (unsigned column = 0; column < m; ++column)
    {
        bitOf[column] =
            std::find(wanted.begin(), wanted.end(), block.qubits[column]) - wanted.begin();
    }
    const std::size_t r = block.rows.size();
    std::vector<LocalPauli> local(r);
    for (std::size_t i = 0; i < r; ++i)
    {
        for (unsigned column = 0; column < m; ++column)
        {
            local[i].x |= static_cast<uint32_t>(block.rows[i].GetX(column)) << bitOf[column];
            local[i].z |= static_cast<uint32_t>(block.rows[i].GetZ(column)) << bitOf[column];
        }
        local[i].phase = block.rows[i].phase;
    }
    block.Materialize();
    std::vector<double>& expectation = block.weights;
    for (std::size_t step = 1; step < expectation.size(); step *= 2)
    {
        for (std::size_t s = 0; s < expectation.size(); ++s)
        {
            if (!(s & step))
            {
                const double a = expectation[s];
                const double b = expectation[s | step];
                expectation[s] = a + b;
                expectation[s | step] = a - b;
            }
        }
    }

    const uint32_t dim = 1U << m;
    QuantumTensorData matrix(std::size_t{dim} * dim);
    std::vector<LocalPauli> products(expectation.size());
    for (std::size_t t = 0; t < products.size(); ++t)
    {
        if (t > 0)
        {
            products[t] = Multiply(products[t & (t - 1)], local[std::countr_zero(t)]);
        }
        const LocalPauli& pauli = products[t];
        const std::complex<double> unit = UNITS[pauli.phase] * (expectation[t] / dim);
        for (uint32_t col = 0; col < dim; ++col)
        {
            matrix[(col ^ pauli.x) * dim + col] += Parity(pauli.z & col) ? -unit : unit;
        }
    }
    return matrix;
}

TypeId
StabilizerBackend::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::StabilizerBackend")
            .SetParent<QuantumBackend>()
            .SetGroupName("Quantum")
            .AddConstructor<StabilizerBackend>()
            .AddAttribute("MaxExactGenerators",
                          "Pauli noise is applied exactly to a group of entangled qubits "
                          "with at most this many stabilizer generators, which is at most "
                          "its number of qubits, and is sampled for a larger group. With 0 "
                          "all noise is sampled.",
                          UintegerValue(12),
                          MakeUintegerAccessor(&StabilizerBackend::m_maxExact),
                          MakeUintegerChecker<uint32_t>(0, 20));
    return tid;
}

StabilizerBackend::StabilizerBackend()
    : m_impl(std::make_unique<Impl>(m_maxExact))
{
    NS_LOG_FUNCTION(this);
}

StabilizerBackend::~StabilizerBackend()
{
    NS_LOG_FUNCTION(this);
}

std::size_t
StabilizerBackend::GetNBlocks() const
{
    return m_impl->m_blocks.size();
}

std::size_t
StabilizerBackend::GetLargestBlockSize() const
{
    std::size_t largest = 0;
    for (const auto& block : m_impl->m_blocks)
    {
        largest = std::max(largest, block.qubits.size());
    }
    return largest;
}

void
StabilizerBackend::DoGenerateQubitsPure(const QuantumTensorData& data,
                                        const std::vector<std::string>& qubits)
{
    m_impl->m_forecastQubit.clear();
    QuantumTensorData rho(data.size() * data.size());
    for (std::size_t row = 0; row < data.size(); ++row)
    {
        for (std::size_t col = 0; col < data.size(); ++col)
        {
            rho[row * data.size() + col] = data[row] * std::conj(data[col]);
        }
    }
    m_impl->Generate(rho, qubits);
}

void
StabilizerBackend::DoGenerateQubitsMixed(const QuantumTensorData& data,
                                         const std::vector<std::string>& qubits)
{
    m_impl->m_forecastQubit.clear();
    m_impl->Generate(data, qubits);
}

void
StabilizerBackend::DoApplyGate(const std::string& gate,
                               const QuantumTensorData& data,
                               const std::vector<std::string>& qubits)
{
    m_impl->m_forecastQubit.clear();
    const CliffordGate& clifford = m_impl->GetGate(gate, data);
    NS_ABORT_MSG_IF(clifford.nQubits != qubits.size(),
                    "A gate on " << clifford.nQubits << " qubit(s) cannot act on " << qubits.size()
                                 << " qubit(s)");
    std::vector<std::size_t> columns;
    const auto block = m_impl->Gather(qubits, columns);
    block->Conjugate(clifford, columns);
}

void
StabilizerBackend::DoApplyOperation(const QuantumOperation& operation,
                                    const std::vector<std::string>& qubits)
{
    m_impl->m_forecastQubit.clear();
    const unsigned n = qubits.size();
    NS_ABORT_MSG_IF(n > MAX_LOCAL_QUBITS,
                    "The stabilizer backend takes operations on at most " << MAX_LOCAL_QUBITS
                                                                          << " qubits");
    std::vector<std::size_t> columns;
    const auto block = m_impl->Gather(qubits, columns);

    // The gates of the operation: a Kraus operator is a gate times the square
    // root of its probability.
    const std::size_t count = operation.GetSize();
    std::vector<QuantumTensorData> gates(count);
    std::vector<LocalPauli> paulis(count);
    bool allPauli = true;
    for (std::size_t j = 0; j < count; ++j)
    {
        const double probability = operation.GetProbability(j);
        if (probability <= 0)
        {
            continue;
        }
        gates[j] = operation.GetKrausOperators()[j];
        for (auto& entry : gates[j])
        {
            entry /= std::sqrt(probability);
        }
        allPauli = Identify(gates[j], n, paulis[j]) && allPauli;
    }

    const std::size_t r = block->rows.size();
    if (allPauli && r <= m_maxExact)
    {
        // A Pauli error flips the signs of the rows it anticommutes with, so
        // the operation mixes the sign patterns.
        std::vector<std::size_t> flips(count, 0);
        bool any = false;
        for (std::size_t j = 0; j < count; ++j)
        {
            for (std::size_t i = 0; i < r && !gates[j].empty(); ++i)
            {
                if (block->Anticommutes(i, paulis[j], columns))
                {
                    flips[j] |= std::size_t{1} << i;
                    any = true;
                }
            }
        }
        if (!any)
        {
            return;
        }
        block->Materialize();
        std::vector<double> mixed(block->weights.size(), 0.0);
        for (std::size_t j = 0; j < count; ++j)
        {
            if (gates[j].empty())
            {
                continue;
            }
            const double probability = operation.GetProbability(j);
            for (std::size_t s = 0; s < mixed.size(); ++s)
            {
                mixed[s ^ flips[j]] += probability * block->weights[s];
            }
        }
        block->weights = std::move(mixed);
        block->Simplify();
        return;
    }

    // Otherwise draw one gate of the operation and apply it.
    double sample = m_impl->m_random->GetValue();
    std::size_t chosen = count;
    for (std::size_t j = 0; j < count; ++j)
    {
        if (gates[j].empty())
        {
            continue;
        }
        chosen = j;
        if (sample < operation.GetProbability(j))
        {
            break;
        }
        sample -= operation.GetProbability(j);
    }
    NS_ABORT_MSG_IF(chosen == count, "A quantum operation without a gate");
    LocalPauli pauli;
    if (Identify(gates[chosen], n, pauli))
    {
        for (std::size_t i = 0; i < r; ++i)
        {
            if (block->Anticommutes(i, pauli, columns))
            {
                block->rows[i].phase ^= 2;
            }
        }
        return;
    }
    CliffordGate clifford;
    NS_ABORT_MSG_UNLESS(MakeClifford(gates[chosen], n, clifford),
                        "The gate " << operation.GetName(chosen) << " of a quantum operation is "
                                    << "not a Clifford gate, so the stabilizer backend cannot "
                                    << "apply it" << ADVICE);
    block->Conjugate(clifford, columns);
}

double
StabilizerBackend::DoGetProbabilityOfZero(const std::string& qubit)
{
    const Impl::Where& where = m_impl->m_where.at(qubit);
    m_impl->m_forecast = where.block->Predict(where.column);
    m_impl->m_forecastQubit = qubit;
    return m_impl->m_forecast.probability0;
}

void
StabilizerBackend::DoProject(const std::string& qubit, unsigned outcome, double probability)
{
    const Impl::Where where = m_impl->m_where.at(qubit);
    Block& block = *where.block;
    const std::size_t column = where.column;
    if (m_impl->m_forecastQubit != qubit)
    {
        m_impl->m_forecast = block.Predict(column);
    }
    const Forecast forecast = m_impl->m_forecast;
    m_impl->m_forecastQubit.clear();

    switch (forecast.kind)
    {
    case Forecast::RANDOM: {
        // Make one row carry all X on the qubit. The measurement replaces
        // that row by +-Z on the qubit, whatever its sign was.
        std::size_t pivot = block.rows.size();
        for (std::size_t i = 0; i < block.rows.size(); ++i)
        {
            if (block.rows[i].GetX(column))
            {
                if (pivot == block.rows.size())
                {
                    pivot = i;
                }
                else
                {
                    block.MultiplyRow(i, pivot);
                }
            }
        }
        block.RemoveRow(pivot);
        break;
    }
    case Forecast::DETERMINED: {
        // Keep the sign patterns that give this outcome.
        if (!block.weights.empty())
        {
            std::size_t mask = 0;
            for (const std::size_t i : forecast.rows)
            {
                mask |= std::size_t{1} << i;
            }
            for (std::size_t s = 0; s < block.weights.size(); ++s)
            {
                const bool one = Parity(s & mask) != forecast.negative;
                block.weights[s] = one == (outcome == 1) ? block.weights[s] / probability : 0.0;
            }
        }
        // The product of these rows is +-Z on the qubit, which is now known:
        // one of them is redundant.
        const std::size_t first = forecast.rows[0];
        for (std::size_t j = 1; j < forecast.rows.size(); ++j)
        {
            block.MultiplyRow(first, forecast.rows[j]);
        }
        block.RemoveRow(first);
        break;
    }
    case Forecast::FREE:
        break;
    }

    // The qubit is now in the state |outcome>, independent of the rest. Clear
    // it from the other rows, by multiplying them with +-Z, and give it a
    // block of its own.
    for (auto& row : block.rows)
    {
        if (row.GetZ(column))
        {
            row.Set(column, false, false);
            row.phase ^= outcome ? 2 : 0;
        }
    }
    block.RemoveColumn(column);
    block.Simplify();
    m_impl->Update(where.block, column);

    m_impl->m_blocks.emplace_back();
    const auto single = std::prev(m_impl->m_blocks.end());
    single->qubits = {qubit};
    PauliRow row(1);
    row.Set(0, false, true);
    row.phase = outcome ? 2 : 0;
    single->rows.push_back(row);
    m_impl->m_where[qubit] = {single, 0};
}

QuantumTensorData
StabilizerBackend::DoPeekDensityMatrix(const std::vector<std::string>& qubits)
{
    // The qubits of different blocks are independent: the density matrix is
    // the product of one matrix per block.
    struct Part
    {
        std::vector<unsigned> bits;      //!< Positions of its qubits in the request
        std::vector<std::string> wanted; //!< Names of its qubits
        QuantumTensorData matrix;        //!< Their density matrix
    };

    std::map<const Block*, Part> parts;
    for (unsigned j = 0; j < qubits.size(); ++j)
    {
        Part& part = parts[&*m_impl->m_where.at(qubits[j]).block];
        part.bits.push_back(j);
        part.wanted.push_back(qubits[j]);
    }
    for (auto& [block, part] : parts)
    {
        part.matrix = Impl::Reduce(*block, part.wanted);
    }

    const std::size_t dim = std::size_t{1} << qubits.size();
    QuantumTensorData matrix(dim * dim);
    for (std::size_t row = 0; row < dim; ++row)
    {
        for (std::size_t col = 0; col < dim; ++col)
        {
            std::complex<double> entry = 1;
            for (const auto& [block, part] : parts)
            {
                std::size_t localRow = 0;
                std::size_t localCol = 0;
                for (std::size_t j = 0; j < part.bits.size(); ++j)
                {
                    localRow |= (row >> part.bits[j] & 1) << j;
                    localCol |= (col >> part.bits[j] & 1) << j;
                }
                entry *= part.matrix[(localRow << part.bits.size()) + localCol];
            }
            matrix[row * dim + col] = entry;
        }
    }
    return matrix;
}

void
StabilizerBackend::DoPartialTrace(const std::vector<std::string>& qubits)
{
    m_impl->m_forecastQubit.clear();
    for (const auto& qubit : qubits)
    {
        const Impl::Where where = m_impl->m_where.at(qubit);
        where.block->TraceColumn(where.column);
        m_impl->m_where.erase(qubit);
        m_impl->Update(where.block, where.column);
    }
}

int64_t
StabilizerBackend::DoAssignStreams(int64_t stream)
{
    m_impl->m_random->SetStream(stream);
    return 1;
}

} // namespace ns3
