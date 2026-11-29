/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_PROTOCOL_HEADER_H
#define QUANTUM_PROTOCOL_HEADER_H

#include "ns3/header.h"

#include <string>
#include <vector>

namespace ns3
{

/**
 * @ingroup quantum
 * Header of the classical messages of the quantum protocols.
 *
 * A quantum protocol alternates local quantum operations with classical
 * messages. Such a message holds measurement outcomes, or the names of the
 * qubits or owners that the receiver has to act on, or both. The header
 * carries a list of bits and a list of names:
 *
 * - one byte with the number of bits, then the bits, eight per byte and the
 *   first bit in the least significant position;
 * - one byte with the number of names, then for each name one byte with its
 *   length followed by its characters.
 */
class QuantumProtocolHeader : public Header
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    QuantumProtocolHeader() = default;

    /**
     * Constructor.
     *
     * @param bits The bits to carry, for example measurement outcomes.
     * @param names The names to carry; at most 255, of at most 255 characters each.
     */
    explicit QuantumProtocolHeader(const std::vector<bool>& bits,
                                   const std::vector<std::string>& names = {});

    /**
     * Get the bits.
     * @return The bits.
     */
    const std::vector<bool>& GetBits() const;

    /**
     * Get the names.
     * @return The names.
     */
    const std::vector<std::string>& GetNames() const;

    TypeId GetInstanceTypeId() const override;
    uint32_t GetSerializedSize() const override;
    void Serialize(Buffer::Iterator start) const override;
    uint32_t Deserialize(Buffer::Iterator start) override;
    void Print(std::ostream& os) const override;

  private:
    std::vector<bool> m_bits;         //!< The bits
    std::vector<std::string> m_names; //!< The names
};

} // namespace ns3

#endif /* QUANTUM_PROTOCOL_HEADER_H */
