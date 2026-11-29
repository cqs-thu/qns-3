/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-protocol-header.h"

#include "ns3/abort.h"
#include "ns3/log.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumProtocolHeader");

NS_OBJECT_ENSURE_REGISTERED(QuantumProtocolHeader);

TypeId
QuantumProtocolHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::QuantumProtocolHeader")
                            .SetParent<Header>()
                            .SetGroupName("Quantum")
                            .AddConstructor<QuantumProtocolHeader>();
    return tid;
}

QuantumProtocolHeader::QuantumProtocolHeader(const std::vector<bool>& bits,
                                             const std::vector<std::string>& names)
    : m_bits(bits),
      m_names(names)
{
    NS_LOG_FUNCTION(this << bits.size() << names.size());
    NS_ABORT_MSG_IF(bits.size() > 255, "A message carries at most 255 bits");
    NS_ABORT_MSG_IF(names.size() > 255, "A message carries at most 255 names");
    for (const auto& name : names)
    {
        NS_ABORT_MSG_IF(name.size() > 255, "The name " << name << " is longer than 255 characters");
    }
}

const std::vector<bool>&
QuantumProtocolHeader::GetBits() const
{
    return m_bits;
}

const std::vector<std::string>&
QuantumProtocolHeader::GetNames() const
{
    return m_names;
}

TypeId
QuantumProtocolHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

uint32_t
QuantumProtocolHeader::GetSerializedSize() const
{
    uint32_t size = 1 + (m_bits.size() + 7) / 8 + 1;
    for (const auto& name : m_names)
    {
        size += 1 + name.size();
    }
    return size;
}

void
QuantumProtocolHeader::Serialize(Buffer::Iterator start) const
{
    NS_LOG_FUNCTION(this << &start);
    start.WriteU8(m_bits.size());
    for (std::size_t first = 0; first < m_bits.size(); first += 8)
    {
        uint8_t byte = 0;
        for (std::size_t i = first; i < std::min(first + 8, m_bits.size()); ++i)
        {
            byte |= static_cast<uint8_t>(m_bits[i]) << (i - first);
        }
        start.WriteU8(byte);
    }
    start.WriteU8(m_names.size());
    for (const auto& name : m_names)
    {
        start.WriteU8(name.size());
        start.Write(reinterpret_cast<const uint8_t*>(name.data()), name.size());
    }
}

uint32_t
QuantumProtocolHeader::Deserialize(Buffer::Iterator start)
{
    NS_LOG_FUNCTION(this << &start);
    m_bits.assign(start.ReadU8(), false);
    for (std::size_t first = 0; first < m_bits.size(); first += 8)
    {
        const uint8_t byte = start.ReadU8();
        for (std::size_t i = first; i < std::min(first + 8, m_bits.size()); ++i)
        {
            m_bits[i] = byte >> (i - first) & 1;
        }
    }
    m_names.assign(start.ReadU8(), "");
    for (auto& name : m_names)
    {
        name.resize(start.ReadU8());
        start.Read(reinterpret_cast<uint8_t*>(name.data()), name.size());
    }
    return GetSerializedSize();
}

void
QuantumProtocolHeader::Print(std::ostream& os) const
{
    os << "bits=";
    for (const bool bit : m_bits)
    {
        os << (bit ? '1' : '0');
    }
    os << " names=";
    for (std::size_t i = 0; i < m_names.size(); ++i)
    {
        os << (i == 0 ? "" : ",") << m_names[i];
    }
}

} // namespace ns3
