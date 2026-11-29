/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-memory.h"

#include "ns3/abort.h"
#include "ns3/log.h"

#include <algorithm>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumMemory");

NS_OBJECT_ENSURE_REGISTERED(QuantumMemory);

TypeId
QuantumMemory::GetTypeId()
{
    static TypeId tid = TypeId("ns3::QuantumMemory")
                            .SetParent<Object>()
                            .SetGroupName("Quantum")
                            .AddConstructor<QuantumMemory>();
    return tid;
}

void
QuantumMemory::AddQubit(const std::string& qubit)
{
    NS_LOG_FUNCTION(this << qubit);
    NS_ABORT_MSG_UNLESS(m_index.insert(qubit).second,
                        "The qubit " << qubit << " is already in the memory");
    m_qubits.push_back(qubit);
}

void
QuantumMemory::RemoveQubit(const std::string& qubit)
{
    NS_LOG_FUNCTION(this << qubit);
    NS_ABORT_MSG_UNLESS(m_index.erase(qubit), "The qubit " << qubit << " is not in the memory");
    m_qubits.erase(std::find(m_qubits.begin(), m_qubits.end(), qubit));
}

std::size_t
QuantumMemory::GetSize() const
{
    return m_qubits.size();
}

std::string
QuantumMemory::GetQubit(std::size_t index) const
{
    NS_ABORT_MSG_IF(index >= m_qubits.size(),
                    "No qubit at position " << index << " in a memory of size " << m_qubits.size());
    return m_qubits[index];
}

std::vector<std::string>
QuantumMemory::GetQubits() const
{
    return m_qubits;
}

bool
QuantumMemory::HasQubit(const std::string& qubit) const
{
    return m_index.count(qubit) > 0;
}

} // namespace ns3
