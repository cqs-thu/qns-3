/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-backend.h"

#include "quantum-operation.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/simulator.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumBackend");

NS_OBJECT_ENSURE_REGISTERED(QuantumBackend);

namespace
{

/**
 * Join names for logging.
 *
 * @param names The names.
 * @return The names separated by commas.
 */
std::string
Join(const std::vector<std::string>& names)
{
    std::ostringstream oss;
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        oss << (i == 0 ? "" : ", ") << names[i];
    }
    return oss.str();
}

/**
 * Format a density matrix for logging.
 *
 * @param data The density matrix.
 * @return One line of text per row of the matrix.
 */
std::string
FormatMatrix(const QuantumTensorData& data)
{
    const std::size_t dim = std::size_t{1} << (CountQubits(data.size()) / 2);
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(6);
    for (std::size_t row = 0; row < dim; ++row)
    {
        oss << "\n ";
        for (std::size_t col = 0; col < dim; ++col)
        {
            const std::complex<double>& entry = data[row * dim + col];
            oss << " (" << entry.real() << (entry.imag() < 0 ? "" : "+") << entry.imag() << "i)";
        }
    }
    return oss.str();
}

} // namespace

TypeId
QuantumBackend::GetTypeId()
{
    static TypeId tid = TypeId("ns3::QuantumBackend").SetParent<Object>().SetGroupName("Quantum");
    return tid;
}

QuantumBackend::QuantumBackend()
{
    NS_LOG_FUNCTION(this);
}

QuantumBackend::~QuantumBackend()
{
    NS_LOG_FUNCTION(this);
}

void
QuantumBackend::RequireValid(const std::vector<std::string>& qubits) const
{
    std::set<std::string> seen;
    for (const auto& qubit : qubits)
    {
        const auto it = m_index.find(qubit);
        NS_ABORT_MSG_IF(it == m_index.end() || !m_valid.count(it->second),
                        "The qubit " << qubit << " does not exist or was traced out");
        NS_ABORT_MSG_UNLESS(seen.insert(qubit).second, "The qubit " << qubit << " is listed twice");
    }
}

void
QuantumBackend::Register(const std::vector<std::string>& qubits)
{
    for (const auto& qubit : qubits)
    {
        const uint64_t index = m_index.size();
        NS_ABORT_MSG_UNLESS(m_index.emplace(qubit, index).second,
                            "The qubit " << qubit << " already exists");
        m_valid.emplace(index, qubit);
    }
}

void
QuantumBackend::GenerateQubitsPure(const std::string& owner,
                                   const QuantumTensorData& data,
                                   const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    const unsigned n = CountQubits(data.size());
    NS_ABORT_MSG_IF(n != qubits.size(),
                    "A state vector of " << n << " qubit(s) given for " << qubits.size()
                                         << " name(s)");
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " " << owner << " generates "
                      << Join(qubits));
    Register(qubits);
    DoGenerateQubitsPure(data, qubits);
}

void
QuantumBackend::GenerateQubitsMixed(const std::string& owner,
                                    const QuantumTensorData& data,
                                    const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    const unsigned nLegs = CountQubits(data.size());
    NS_ABORT_MSG_IF(nLegs % 2 != 0 || nLegs / 2 != qubits.size(),
                    "A density matrix with " << data.size() << " entries given for "
                                             << qubits.size() << " name(s)");
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " " << owner << " generates "
                      << Join(qubits));
    Register(qubits);
    DoGenerateQubitsMixed(data, qubits);
}

void
QuantumBackend::ApplyGate(const std::string& owner,
                          const std::string& gate,
                          const QuantumTensorData& data,
                          const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << gate << qubits.size());
    RequireValid(qubits);
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " " << owner << " applies " << gate
                      << " to " << Join(qubits));
    DoApplyGate(gate, data, qubits);
}

void
QuantumBackend::ApplyOperation(const QuantumOperation& operation,
                               const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << qubits.size());
    RequireValid(qubits);
    NS_ABORT_MSG_IF(operation.GetNQubits() != qubits.size(),
                    "An operation on " << operation.GetNQubits() << " qubit(s) cannot act on "
                                       << qubits.size() << " qubit(s)");
    NS_LOG_LOGIC("At " << Simulator::Now().As(Time::S) << " a quantum operation acts on "
                       << Join(qubits));
    DoApplyOperation(operation, qubits);
}

QuantumMeasurement
QuantumBackend::Measure(const std::string& owner, const std::string& qubit, double sample)
{
    NS_LOG_FUNCTION(this << owner << qubit << sample);
    RequireValid({qubit});
    const double probability0 = std::clamp(DoGetProbabilityOfZero(qubit), 0.0, 1.0);
    QuantumMeasurement result;
    result.distribution = {probability0, 1 - probability0};
    result.outcome = sample < probability0 ? 0 : 1;
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " " << owner << " measures " << qubit
                      << " and gets " << result.outcome << " (probability of 0: " << probability0
                      << ")");
    DoProject(qubit, result.outcome, result.distribution[result.outcome]);
    return result;
}

double
QuantumBackend::PostSelect(const std::string& owner, const std::string& qubit, unsigned outcome)
{
    NS_LOG_FUNCTION(this << owner << qubit << outcome);
    NS_ABORT_MSG_IF(outcome > 1, "A measurement outcome is 0 or 1, got " << outcome);
    RequireValid({qubit});
    const double probability0 = std::clamp(DoGetProbabilityOfZero(qubit), 0.0, 1.0);
    const double probability = outcome ? 1 - probability0 : probability0;
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " " << owner << " post-selects " << qubit
                      << " on " << outcome << " (probability " << probability << ")");
    NS_ABORT_MSG_IF(probability <= 0.0,
                    "Cannot project the qubit " << qubit << " onto the impossible outcome "
                                                << outcome);
    DoProject(qubit, outcome, probability);
    return probability;
}

QuantumTensorData
QuantumBackend::PeekDensityMatrix(const std::string& owner, const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    RequireValid(qubits);
    const QuantumTensorData densityMatrix = DoPeekDensityMatrix(qubits);
    NS_LOG_INFO(
        "At " << Simulator::Now().As(Time::S) << " " << owner << " peeks the density matrix of "
              << Join(qubits) << ":"
              << (qubits.size() < 4 ? FormatMatrix(densityMatrix) : " (too large to print)"));
    return densityMatrix;
}

double
QuantumBackend::CalculateFidelity(const std::pair<std::string, std::string>& epr)
{
    NS_LOG_FUNCTION(this << epr.first << epr.second);
    RequireValid({epr.first, epr.second});
    const QuantumTensorData rho = DoPeekDensityMatrix({epr.first, epr.second});
    // <Bell| rho |Bell> only involves the entries between |00> and |11>.
    const std::complex<double> fidelity = (rho[0] + rho[3] + rho[12] + rho[15]) / 2.0;
    NS_ABORT_MSG_IF(std::abs(fidelity.imag()) > QUANTUM_EPSILON,
                    "The fidelity is not a real number");
    NS_LOG_INFO("The fidelity of (" << epr.first << ", " << epr.second << ") is "
                                    << fidelity.real());
    return fidelity.real();
}

void
QuantumBackend::PartialTrace(const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << qubits.size());
    RequireValid(qubits);
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " tracing out " << Join(qubits));
    DoPartialTrace(qubits);
    for (const auto& qubit : qubits)
    {
        m_valid.erase(m_index.at(qubit));
    }
}

void
QuantumBackend::Compact()
{
    NS_LOG_FUNCTION(this);
    DoCompact();
}

bool
QuantumBackend::IsValid(const std::vector<std::string>& qubits) const
{
    return std::all_of(qubits.begin(), qubits.end(), [this](const std::string& qubit) {
        const auto it = m_index.find(qubit);
        return it != m_index.end() && m_valid.count(it->second) > 0;
    });
}

std::vector<std::string>
QuantumBackend::GetValidQubits() const
{
    std::vector<std::string> valid;
    valid.reserve(m_valid.size());
    for (const auto& [index, qubit] : m_valid)
    {
        valid.push_back(qubit);
    }
    return valid;
}

std::size_t
QuantumBackend::GetNQubits() const
{
    return m_valid.size();
}

int64_t
QuantumBackend::AssignStreams(int64_t stream)
{
    NS_LOG_FUNCTION(this << stream);
    return DoAssignStreams(stream);
}

void
QuantumBackend::DoCompact()
{
}

int64_t
QuantumBackend::DoAssignStreams(int64_t stream)
{
    return 0;
}

} // namespace ns3
