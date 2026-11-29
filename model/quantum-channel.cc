/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-channel.h"

#include "quantum-error-model.h"
#include "quantum-net-device.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/packet.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumChannel");

NS_OBJECT_ENSURE_REGISTERED(QuantumChannel);

TypeId
QuantumChannel::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::QuantumChannel")
            .SetParent<Channel>()
            .SetGroupName("Quantum")
            .AddConstructor<QuantumChannel>()
            .AddAttribute("Delay",
                          "Time a qubit takes to cross the channel.",
                          TimeValue(Seconds(0)),
                          MakeTimeAccessor(&QuantumChannel::m_delay),
                          MakeTimeChecker(Time(0)))
            .AddAttribute("ErrorModel",
                          "Noise that a qubit suffers when it crosses the channel. The "
                          "DefaultChannelErrorModel of QuantumPhyEntity if left unset.",
                          PointerValue(),
                          MakePointerAccessor(&QuantumChannel::m_errorModel),
                          MakePointerChecker<QuantumErrorModel>());
    return tid;
}

QuantumChannel::QuantumChannel()
{
    NS_LOG_FUNCTION(this);
}

QuantumChannel::~QuantumChannel()
{
    NS_LOG_FUNCTION(this);
}

void
QuantumChannel::DoDispose()
{
    NS_LOG_FUNCTION(this);
    m_devices.clear();
    m_errorModel = nullptr;
    Channel::DoDispose();
}

void
QuantumChannel::Attach(Ptr<QuantumNetDevice> device)
{
    NS_LOG_FUNCTION(this << device);
    NS_ABORT_MSG_IF(m_devices.size() == 2, "A quantum channel has two ends");
    m_devices.push_back(device);
}

void
QuantumChannel::TransmitStart(const std::string& qubit,
                              Ptr<Packet> packet,
                              Ptr<QuantumNetDevice> src)
{
    NS_LOG_FUNCTION(this << qubit << packet << src);
    Ptr<QuantumNetDevice> dst = GetPeer(PeekPointer(src));
    NS_ABORT_MSG_UNLESS(dst, "The quantum channel has no device at the other end");
    Simulator::ScheduleWithContext(dst->GetNode()->GetId(),
                                   m_delay,
                                   &QuantumNetDevice::ReceiveQubit,
                                   dst,
                                   qubit,
                                   packet->Copy());
}

std::size_t
QuantumChannel::GetNDevices() const
{
    return m_devices.size();
}

Ptr<NetDevice>
QuantumChannel::GetDevice(std::size_t i) const
{
    return GetQuantumDevice(i);
}

Ptr<QuantumNetDevice>
QuantumChannel::GetQuantumDevice(std::size_t i) const
{
    NS_ABORT_MSG_IF(i >= m_devices.size(), "The quantum channel has no device " << i);
    return m_devices[i];
}

Ptr<QuantumNetDevice>
QuantumChannel::GetPeer(const QuantumNetDevice* device) const
{
    for (const auto& candidate : m_devices)
    {
        if (PeekPointer(candidate) != device)
        {
            return m_devices.size() == 2 ? candidate : nullptr;
        }
    }
    return nullptr;
}

Time
QuantumChannel::GetDelay() const
{
    return m_delay;
}

Ptr<QuantumErrorModel>
QuantumChannel::GetErrorModel() const
{
    return m_errorModel;
}

void
QuantumChannel::SetErrorModel(Ptr<QuantumErrorModel> model)
{
    NS_LOG_FUNCTION(this << model);
    m_errorModel = model;
}

} // namespace ns3
