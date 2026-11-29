/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-error-model.h"

#include "ns3/double.h"
#include "ns3/log.h"

#include <cmath>
#include <sstream>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumErrorModel");

namespace
{

/**
 * Build the dephasing accumulated in a memory.
 *
 * @param duration Time spent in the memory.
 * @param coherenceTime Coherence time of the memory.
 * @return A Pauli Z error with probability (1 - exp(-duration / coherenceTime)) / 2.
 */
QuantumOperation
MakeDephasing(Time duration, Time coherenceTime)
{
    const double probability =
        (1 - std::exp(-duration.GetSeconds() / coherenceTime.GetSeconds())) / 2;
    return {{QuantumGate::IDENTITY, QuantumGate::PAULI_Z},
            {QuantumMatrix::IDENTITY, QuantumMatrix::PAULI_Z},
            {1 - probability, probability}};
}

} // namespace

NS_OBJECT_ENSURE_REGISTERED(QuantumErrorModel);

TypeId
QuantumErrorModel::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::QuantumErrorModel").SetParent<Object>().SetGroupName("Quantum");
    return tid;
}

NS_OBJECT_ENSURE_REGISTERED(TimeDephasingErrorModel);

TypeId
TimeDephasingErrorModel::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::TimeDephasingErrorModel")
            .SetParent<QuantumErrorModel>()
            .SetGroupName("Quantum")
            .AddConstructor<TimeDephasingErrorModel>()
            .AddAttribute("CoherenceTime",
                          "Coherence time of the memory; a longer time means less noise.",
                          TimeValue(Seconds(1)),
                          MakeTimeAccessor(&TimeDephasingErrorModel::m_coherenceTime),
                          MakeTimeChecker(NanoSeconds(1)));
    return tid;
}

QuantumOperation
TimeDephasingErrorModel::GetOperation(Time elapsed) const
{
    NS_LOG_FUNCTION(this << elapsed);
    return MakeDephasing(elapsed, m_coherenceTime);
}

bool
TimeDephasingErrorModel::IsTimeAdditive() const
{
    // exp(-s / T) * exp(-t / T) = exp(-(s + t) / T): two waits compose into one.
    return true;
}

std::string
TimeDephasingErrorModel::GetDescription() const
{
    std::ostringstream oss;
    oss << "TimeDephasingErrorModel with coherence time " << m_coherenceTime.As(Time::S);
    return oss.str();
}

NS_OBJECT_ENSURE_REGISTERED(GateDephasingErrorModel);

TypeId
GateDephasingErrorModel::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::GateDephasingErrorModel")
            .SetParent<QuantumErrorModel>()
            .SetGroupName("Quantum")
            .AddConstructor<GateDephasingErrorModel>()
            .AddAttribute("CoherenceTime",
                          "Coherence time of the memory in which the gate is modeled to wait.",
                          TimeValue(Seconds(1)),
                          MakeTimeAccessor(&GateDephasingErrorModel::m_coherenceTime),
                          MakeTimeChecker(NanoSeconds(1)))
            .AddAttribute("GateDuration",
                          "Duration of the wait that models the gate.",
                          TimeValue(MicroSeconds(200)),
                          MakeTimeAccessor(&GateDephasingErrorModel::m_gateDuration),
                          MakeTimeChecker(Time(0)));
    return tid;
}

QuantumOperation
GateDephasingErrorModel::GetOperation(Time elapsed) const
{
    NS_LOG_FUNCTION(this << elapsed);
    return MakeDephasing(m_gateDuration, m_coherenceTime);
}

bool
GateDephasingErrorModel::IsTimeAdditive() const
{
    return false;
}

std::string
GateDephasingErrorModel::GetDescription() const
{
    std::ostringstream oss;
    oss << "GateDephasingErrorModel with coherence time " << m_coherenceTime.As(Time::S)
        << " and gate duration " << m_gateDuration.As(Time::S);
    return oss.str();
}

NS_OBJECT_ENSURE_REGISTERED(DepolarizingErrorModel);

TypeId
DepolarizingErrorModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::DepolarizingErrorModel")
                            .SetParent<QuantumErrorModel>()
                            .SetGroupName("Quantum")
                            .AddConstructor<DepolarizingErrorModel>()
                            .AddAttribute("Fidelity",
                                          "Probability that the qubit is left alone.",
                                          DoubleValue(0.95),
                                          MakeDoubleAccessor(&DepolarizingErrorModel::m_fidelity),
                                          MakeDoubleChecker<double>(0.0, 1.0));
    return tid;
}

QuantumOperation
DepolarizingErrorModel::GetOperation(Time elapsed) const
{
    NS_LOG_FUNCTION(this << elapsed);
    const double error = (1 - m_fidelity) / 3;
    return {
        {QuantumGate::IDENTITY, QuantumGate::PAULI_X, QuantumGate::PAULI_Y, QuantumGate::PAULI_Z},
        {QuantumMatrix::IDENTITY,
         QuantumMatrix::PAULI_X,
         QuantumMatrix::PAULI_Y,
         QuantumMatrix::PAULI_Z},
        {m_fidelity, error, error, error}};
}

bool
DepolarizingErrorModel::IsTimeAdditive() const
{
    return false;
}

std::string
DepolarizingErrorModel::GetDescription() const
{
    std::ostringstream oss;
    oss << "DepolarizingErrorModel with fidelity " << m_fidelity;
    return oss.str();
}

double
DepolarizingErrorModel::GetFidelity() const
{
    return m_fidelity;
}

NS_OBJECT_ENSURE_REGISTERED(BitFlipErrorModel);

TypeId
BitFlipErrorModel::GetTypeId()
{
    static TypeId tid = TypeId("ns3::BitFlipErrorModel")
                            .SetParent<QuantumErrorModel>()
                            .SetGroupName("Quantum")
                            .AddConstructor<BitFlipErrorModel>()
                            .AddAttribute("ErrorRate",
                                          "Probability that the qubit is flipped.",
                                          DoubleValue(0.0),
                                          MakeDoubleAccessor(&BitFlipErrorModel::m_errorRate),
                                          MakeDoubleChecker<double>(0.0, 1.0));
    return tid;
}

QuantumOperation
BitFlipErrorModel::GetOperation(Time elapsed) const
{
    NS_LOG_FUNCTION(this << elapsed);
    return {{QuantumGate::IDENTITY, QuantumGate::PAULI_X},
            {QuantumMatrix::IDENTITY, QuantumMatrix::PAULI_X},
            {1 - m_errorRate, m_errorRate}};
}

bool
BitFlipErrorModel::IsTimeAdditive() const
{
    return false;
}

std::string
BitFlipErrorModel::GetDescription() const
{
    std::ostringstream oss;
    oss << "BitFlipErrorModel with error rate " << m_errorRate;
    return oss.str();
}

} // namespace ns3
