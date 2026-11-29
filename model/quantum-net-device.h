/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_NET_DEVICE_H
#define QUANTUM_NET_DEVICE_H

#include "ns3/callback.h"
#include "ns3/net-device.h"
#include "ns3/traced-callback.h"

#include <string>

namespace ns3
{

class QuantumChannel;

/**
 * @ingroup quantum
 * The end of a quantum channel on a node: the interface through which qubits
 * leave and enter the node.
 *
 * A quantum device carries qubits, not packets. It is a NetDevice for the
 * reason that NonCommunicatingNetDevice of the spectrum module is one: the
 * node, device and channel structure of ns-3 is built on NetDevice. It takes
 * no part in the protocol stack, and Send() refuses every packet.
 *
 * SendQubit() hands a qubit of the node to the channel, together with a
 * packet that describes it to the receiver. From then on the qubit is in no
 * memory. After the delay of the channel the device at the other end puts the
 * qubit into the memory of its node, the channel having acted on it, and
 * calls the receive callback.
 */
class QuantumNetDevice : public NetDevice
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    QuantumNetDevice();
    ~QuantumNetDevice() override;

    /// Called when a qubit has arrived: the device, the name of the qubit, and
    /// the packet that was sent along with it.
    using QubitReceiveCallback =
        Callback<void, Ptr<QuantumNetDevice>, const std::string&, Ptr<Packet>>;

    /**
     * Attach the device to a quantum channel.
     *
     * @param channel The channel.
     */
    void Attach(Ptr<QuantumChannel> channel);

    /**
     * Get the quantum channel of the device.
     *
     * @return The channel, or null if the device is not attached.
     */
    Ptr<QuantumChannel> GetQuantumChannel() const;

    /**
     * Get the device at the other end of the channel.
     *
     * @return The peer device, or null if there is none yet.
     */
    Ptr<QuantumNetDevice> GetPeer() const;

    /**
     * Send a qubit of this node to the node at the other end of the channel.
     *
     * @param qubit Name of the qubit; this node must hold it.
     * @param packet A description of the qubit for the receiver, which
     *               travels with it; null for none.
     */
    void SendQubit(const std::string& qubit, Ptr<Packet> packet = nullptr);

    /**
     * Take delivery of a qubit; called by the channel.
     *
     * @param qubit Name of the qubit.
     * @param packet The packet that was sent along with it.
     */
    void ReceiveQubit(const std::string& qubit, Ptr<Packet> packet);

    /**
     * Set the function to call when a qubit has arrived.
     *
     * @param callback The function.
     */
    void SetQubitReceiveCallback(QubitReceiveCallback callback);

    /**
     * TracedCallback signature for a qubit that leaves or enters the device.
     *
     * @param qubit Name of the qubit.
     * @param packet The packet that travels with it.
     */
    typedef void (*QubitTracedCallback)(const std::string& qubit, Ptr<const Packet> packet);

    // Inherited from NetDevice. A quantum device has no address and no MTU,
    // and it sends no packets.
    void SetIfIndex(const uint32_t index) override;
    uint32_t GetIfIndex() const override;
    Ptr<Channel> GetChannel() const override;
    void SetAddress(Address address) override;
    Address GetAddress() const override;
    bool SetMtu(const uint16_t mtu) override;
    uint16_t GetMtu() const override;
    bool IsLinkUp() const override;
    void AddLinkChangeCallback(Callback<void> callback) override;
    bool IsBroadcast() const override;
    Address GetBroadcast() const override;
    bool IsMulticast() const override;
    Address GetMulticast(Ipv4Address multicastGroup) const override;
    Address GetMulticast(Ipv6Address addr) const override;
    bool IsBridge() const override;
    bool IsPointToPoint() const override;
    bool Send(Ptr<Packet> packet, const Address& dest, uint16_t protocolNumber) override;
    bool SendFrom(Ptr<Packet> packet,
                  const Address& source,
                  const Address& dest,
                  uint16_t protocolNumber) override;
    Ptr<Node> GetNode() const override;
    void SetNode(Ptr<Node> node) override;
    bool NeedsArp() const override;
    void SetReceiveCallback(NetDevice::ReceiveCallback cb) override;
    void SetPromiscReceiveCallback(PromiscReceiveCallback cb) override;
    bool SupportsSendFrom() const override;

  protected:
    void DoDispose() override;

  private:
    Ptr<Node> m_node;                       //!< The node of the device
    Ptr<QuantumChannel> m_channel;          //!< The channel of the device
    uint32_t m_ifIndex{0};                  //!< Interface index
    QubitReceiveCallback m_receiveCallback; //!< Called when a qubit has arrived

    /// Trace fired when a qubit leaves the device.
    TracedCallback<const std::string&, Ptr<const Packet>> m_txTrace;
    /// Trace fired when a qubit has entered the device.
    TracedCallback<const std::string&, Ptr<const Packet>> m_rxTrace;
};

} // namespace ns3

#endif /* QUANTUM_NET_DEVICE_H */
