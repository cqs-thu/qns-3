/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-channel-helper.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/quantum-channel.h"
#include "ns3/quantum-net-device.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumChannelHelper");

QuantumChannelHelper::QuantumChannelHelper()
{
    m_channelFactory.SetTypeId("ns3::QuantumChannel");
}

void
QuantumChannelHelper::SetChannelAttribute(const std::string& name, const AttributeValue& value)
{
    m_channelFactory.Set(name, value);
}

NetDeviceContainer
QuantumChannelHelper::Install(Ptr<Node> a, Ptr<Node> b) const
{
    NS_LOG_FUNCTION(this << a << b);
    NS_ABORT_MSG_IF(a == b, "A quantum channel links two different nodes");
    Ptr<QuantumChannel> channel = m_channelFactory.Create<QuantumChannel>();
    NetDeviceContainer devices;
    for (const auto& node : {a, b})
    {
        Ptr<QuantumNetDevice> device = CreateObject<QuantumNetDevice>();
        node->AddDevice(device);
        device->Attach(channel);
        devices.Add(device);
    }
    return devices;
}

NetDeviceContainer
QuantumChannelHelper::Install(const NodeContainer& c) const
{
    NS_ABORT_MSG_IF(c.GetN() != 2, "A quantum channel links two nodes, got " << c.GetN());
    return Install(c.Get(0), c.Get(1));
}

Ptr<QuantumChannel>
QuantumChannelHelper::GetChannel(Ptr<Node> a, Ptr<Node> b)
{
    for (uint32_t i = 0; i < a->GetNDevices(); ++i)
    {
        Ptr<QuantumNetDevice> device = DynamicCast<QuantumNetDevice>(a->GetDevice(i));
        if (device && device->GetPeer() && device->GetPeer()->GetNode() == b)
        {
            return device->GetQuantumChannel();
        }
    }
    return nullptr;
}

} // namespace ns3
